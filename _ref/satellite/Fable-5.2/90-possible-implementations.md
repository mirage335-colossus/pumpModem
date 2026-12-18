# Possible implementations: options, what each rests on, and what could go wrong

17 December 2026 · cross-cutting synthesis of the notes, evidence reviews and theoretical calculations in this directory, with no new web research · research only: no modem code changed, nothing here has been built or tested

Built from the topic notes [10][n10], [20][n20], [30][n30], [40][n40], [50][n50], [60][n60], [65][n65], [70][n70], [80][n80] and [85][n85]; the theoretical calculations indexed in the [calculation README][calc], chiefly the [residual budget][calc-rb], [pass kinematics][calc-dk] and [tone-loss tables][calc-tl]; and the evidence reviews, cited by abbreviation: [repository context][r-mm] (MM), [compensation practice][r-dc] (DC), [kinematics][r-dk] (DK), [estimation][r-es] (ES), [orbit refinement][r-or] (OR), [orbit prediction][r-op] (OP), [satellites][r-lt] (LT), [link budget and rules][r-lb] (LB), [propagation][r-pf] (PF), [station hardware][r-ic] (IC) and [software and data][r-sw] (SW).

This note lists ways the Matrix Modem could be used through a linear-transponder satellite. **It is a set of options, not a design, and none of it has been tried.** The evidence supports a general shape: each station removes the predicted Doppler of its own hop smoothly; the receiver treats what is left as a few unknowns per pass and searches them inside the decode; the constant frequency error, which no orbit model contains, is reduced by measurement and carried as a per-satellite correction; and tone length and copies are chosen by configuration for the path. Every part of that shape rests on something unmeasured: how an IC-7100 behaves at a frequency step, RS-44's translation error, the real timing error of public elements for these satellites, the fade depths, and whether a signal weak enough to go unnoticed can be collected at an omnidirectional antenna at all. **Better implementations than any listed here may exist**; the last sections say where they might be found and what should be measured before any of this is believed.

## How to read this note

- **Each option** is stated with what supports it, what it rests on, and what could go wrong. "Supports" means a source or calculation in this directory points that way. It does not mean demonstrated on this modem.
- **Labels** are the reviews' own: `[measured]`, `[derived]`, `[modelled]`, `[standard]`, `[documentation]`, `[operator report]`, `[review inference]`. Figures from `calc/` are `[modelled]` and theoretical. Statements about how options fit together are this note's own `[review inference]` unless labelled otherwise.
- **Terms.** A *hop* is one leg, ground to satellite or satellite to ground. The *timing error* δt is everything that moves the predicted Doppler curve earlier or later (orbit along-track error, clock, latency, station position). The *constant* f₀ is the frequency error that stays put over a pass: the satellite's translation-oscillator error plus both radios' reference errors. A *word* is the modem's ten-bit unit of 32 tones. The *pedestal* is the transponder's own noise as heard on the downlink.
- **The project's stated preferences** are taken as constraints ([MM §10][r-mm]): adapt at the receiver before changing the transmit format; evaluate frequency and drift hypotheses inside the decode instead of as an outer loop; prefer a uniform modest loss to a design that can fail drastically; keep signal processing in the native application.

## What any implementation has to do

The notes reduce to ten jobs. An implementation that skips one fails on that one, whatever it does well elsewhere.

1. **Predict the Doppler of its own hop**: current elements, a propagator, a station position, and a clock ([note 20][n20], [note 85][n85]).
2. **Apply the prediction without damaging the tone lattice**: a correction that jumps inside a tone or a word costs energy ([tone-loss Table 4][calc-tl]; [note 60][n60]).
3. **Keep the signal inside the radio's passband** while doing so; a tone the filter has removed cannot be recovered by searching `[documentation]` ([MM §2][r-mm]).
4. **Absorb the constant error** f₀, which is 66 Hz in the best-calibrated case and kilohertz uncalibrated ([note 80][n80]).
5. **Absorb the timing error** δt, which leaves an offset that follows the Doppler-rate curve ([note 10][n10]).
6. **Absorb drift** from the radios and the transponder, 1 to 4 Hz/s in the moderate cases ([note 80][n80]).
7. **Survive fading and gaps**: rotation nulls every few seconds, polarisation nulls, ground reflection, a transponder that shares its power ([note 40][n40]).
8. **Close the link at a level that does not bother other users**, with an omnidirectional antenna ([note 50][n50]).
9. **Give both stations the same channel**, which on a transponder is a frequency at the satellite, not a dial reading.
10. **Handle the transponder's sense**: an inverting transponder mirrors the audio spectrum `[review inference]` ([DK §6][r-dk]).

## A. Who corrects what

**A1. Each station corrects its own hop, so the signal is constant at the satellite.** The sender pre-corrects its uplink so that the signal arrives at the satellite on the agreed frequency; the receiver corrects its downlink.

- *Supports.* This is the long-standing amateur rule and what "full Doppler tuning" in tracking programs implements `[documentation]` ([DK §6][r-dk]; [DC §1][r-dc]). It is also the professional pattern: a satellite NB-IoT terminal pre-compensates from its position and a broadcast ephemeris `[standard]` ([DC §8][r-dc]). That precedent works with ephemeris seconds to 15 minutes old (validity read from a search excerpt), a budget of ±0.1 to 0.2 ppm, and the transponder's own frequency error left to the network; none of those three conditions holds for an amateur station using day-old public elements. Each station needs only its own geometry. The signal stands still in the passband, which is the least intrusive behaviour for other users, and any number of receivers anywhere in the footprint can listen without knowing where the sender is.
- *Rests on.* Both stations having elements, position and time. The sender's errors arrive at the receiver undiminished ([note 80][n80], row S5).
- *Could go wrong.* A sender with a poor clock or locator cannot be fixed by the receiver. About half of stations kept a fixed frequency at the satellite in one 2010 survey `[operator report]`, so other signals in the passband will still move through the channel.

**A2. The receiver corrects both hops; the sender transmits on a fixed frequency.** The receiver must then know or search the sender's position to compute the uplink Doppler. The signal walks through the passband by the whole uplink shift, ±3.4 kHz on a 2 m uplink and ±10 kHz on a 70 cm uplink `[modelled]` ([kinematics][calc-dk]), inside transponders 20 to 100 kHz wide ([LT §2][r-lt]). It suits a sender with no computer and little else. It is the opposite of unobtrusive.

**A3. The sender corrects both hops for one receiver.** The receiver then needs no correction at all, which might suit a very simple receive-only pager, but only one location is served and the signal walks for everyone else.

A1 is the only one of the three with practice behind it. A mixed population is possible: an A1 receiver's own search (section C) would see an A2 sender as a signal with a large, predictable extra drift if the sender's position were known.

## B. Where a station applies its correction

**B1. Step the radio's dial by computer control, as tracking programs do.**

- *Supports.* Established practice. SatPC32 computes once a second and retunes past a 70 Hz threshold by default; Gpredict cycles at 1 s `[documentation]` ([DC §2][r-dc]). At ten updates a second the worst step is 4 to 16 Hz at 435.6 MHz `[derived]` ([DC §5][r-dc]). An IC-7100 frequency write with its acknowledgement takes 8.9 ms at 19,200 baud `[derived]`, and its synthesiser is a direct digital one with no loop to settle `[documentation]` ([IC §2, §7][r-ic]).
- *Rests on.* How the radio behaves at a step: whether RF phase is continuous, whether the receiver mutes, how long a command takes to act, and whether a write is accepted while transmitting. None is documented or measured for the IC-7100; transmit retuning rests on two mailing-list posts, and the IC-7100 is absent from WSJT-X's (non-exhaustive) list of radios known to accept it ([IC limits][r-ic]; [DC §3.2][r-dc]).
- *Could go wrong.* The one documented safe-step rule is a dial step of at most half the tone spacing `[documentation]`, `[review inference]` ([DC §3.2][r-dc]). At 6.25 Hz spacing and 160 Hz/s that is a step every 20 ms. If phase is kept across steps, 16 Hz steps cost a 160 ms tone 0.5 dB and 40 Hz steps 15 dB; if phase is random after each step, a detector that sums coherently across the tone loses several decibels `[modelled]` ([tone-loss Table 4][calc-tl]). Stepping suits the short, widely spaced tones far better than the reference lattice.

**B2. Hold the dial still for a word; correct smoothly in the audio; retune only between words.** On transmit the tone lattice is moved by a phase-continuous numerically controlled oscillator following the predicted curve. On receive the captured audio is counter-rotated by the predicted curve before the tone projections, or the projections are evaluated along it.

- *Supports.* It matches both professional norms found: keep RF phase continuous while sweeping `[standard: CCSDS]`, and do not change pre-compensation inside a repetition `[standard: 3GPP]` ([note 60][n60]). It is what WSJT-X does for radios that cannot retune in transmit (one setting per period, computed for mid-period), and Earth-Moon-Earth operators moved their correction into a separate oscillator for the same reason `[documentation]`, `[operator report]` ([DC §3.2][r-dc]). The modem's transmit signal is one constant-amplitude tone at a time, so sliding it changes neither amplitude nor peak power. One evaluation of the prediction per second with cubic interpolation stays within 0.01 Hz `[derived]` ([note 60][n60]).
- *Rests on.* The uncorrected movement inside one word fitting the radio's passband beside the tone pool. In the worst word of a 500 km overhead pass at 435.1 MHz a 5.12 s word moves 814 Hz and a 12.8 s word 2.03 kHz; on the RS-44-like example 271 and 678 Hz; at 145.9 MHz a third of each `[modelled]` ([kinematics Table 3][calc-dk]). The reference lattice occupies 450 to 2643.75 Hz of audio and its guarded pool 1475 to 2268.75 Hz `[documentation]` ([MM][r-mm]). So this arrangement fits a narrow pool, short words, the lower band or the higher satellites, and does not fit the full reference lattice with long words on a 70 cm hop of a low satellite.
- *Could go wrong.* The latency between the audio and the antenna has to be known, because an unknown delay is a timing error: 35 ms is 3.5 to 10 Hz at 435 MHz `[review inference]`, `[derived]` ([IC §14][r-ic]). The radio's sound interface runs on its own clock, not the radio's reference `[documentation]` ([IC §6][r-ic]), so sample-rate error is a separate small term. The dial change between words has unmeasured cross-band timing.

**B3. Step the dial inside a word and cancel each step in the audio at the same instant.** This keeps the signal centred in the passband for long words. It depends on knowing the command-to-effect delay to a few milliseconds, which nobody has measured, and a mistimed pair of steps produces exactly the discontinuity B2 avoids. It is listed for completeness.

**B4. Receive on a wide-band receiver at a fixed tuning and correct entirely in software.** A capture a few tens of kilohertz wide contains the whole downlink Doppler swing (±9 to ±10 kHz at 435 MHz), the beacon of RS-44 (5 kHz below its passband edge) and the pedestal.

- *Supports.* No receive dial steps at all. The application's wide 32 kHz front end with a ±9.5 kHz edge is the nearest existing geometry `[documentation]` ([MM §2][r-mm]). The same second receiver is what any measurement of the station's own returned signal needs, since one IC-7100 cannot hear its own echo except marginally at the horizon of the highest satellites: its turnaround is 22 to 30 ms, measured on one band of one unit with the cross-band figure not found, against a round trip of 3 to 31 ms `[measured]`, `[derived]` ([IC §5][r-ic]).
- *Rests on.* A second receiver with a usable noise figure and a known reference, and the IC-7100's own receive path not being required. Whether the IC-7100 can deliver a wide capture itself is not established; the properties of its 12 kHz output were not found ([IC limits][r-ic]).
- *Could go wrong.* While the station transmits on 2 m, the third harmonic lands 1.8 to 2.1 MHz above the RS-44 and FO-29 downlinks `[derived]`; the documented remedy is a diplexer of about 60 dB ahead of the 70 cm receiver `[operator report]` ([IC §10][r-ic]). An inexpensive receiver's reference error adds to f₀ unless it is calibrated.

**B5. Do not counter-rotate at all; evaluate the decode along predicted trajectories.** Instead of correcting the samples once, the receiver forms its tone sums along each hypothesised trajectory (prediction plus a candidate δt and f₀). This is B2's receive side merged with the search of section C. Radar's long coherent integration under motion is this same operation, and the estimation review found no special transform necessary at these delay slips `[review inference]` ([ES §3][r-es]; [note 65][n65]).

## C. What the receiver searches after the prediction

The residual has a constant part, a part that follows the rate curve, and a drift ([note 80][n80]). Four structures could absorb them. They are not exclusive.

**C1. Per word, search an offset within a declared bound and a drift within a declared rate.** This is what the application's existing controls describe: a Tuned RX error (presets of ±15, ±30 and ±100 Hz, limit 3,500 Hz) and a Slew override `[documentation]` ([MM §2, §3][r-mm]).

- *Supports.* It needs no model of the pass. In the calibrated moderate cases the budget's linear sum is 77 to 181 Hz with 1.3 to 3.8 Hz/s `[modelled]` ([budget Table D][calc-rb]), which is arithmetically inside the ±593.75 Hz moving window of the guarded coded-MFSK geometry and near the 1.8 Hz/s the application already plans for an IC-7100 pair at 450 MHz.
- *Rests on.* The declared ranges behaving on a fading satellite path as they did on synthetic terrestrial replays. That is untested.
- *Could go wrong.* The application charges drift as an unshaped rate limit: the departure from a straight line is taken as S·T/2 for a path free to reverse. A predicted residual is smooth, so that bound overcharges it by one to two orders of magnitude (407 Hz against 4.3 Hz for a 5.12 s word at 159 Hz/s) `[derived]`, `[review inference]` ([note 65][n65]). The repository has no structure for a supplied trajectory with a small error ([MM gaps][r-mm]). Uncalibrated, f₀ is kilohertz and falls in the wide geometries or beyond them. And each word is searched afresh, so nothing learned on one word helps the next.

**C2. Per pass, search the pair (δt, f₀), shared by every word.** The residual is modelled as δt times the predicted rate curve plus a constant.

- *Supports.* Element error is almost all along the track `[measured]` ([OP summary][r-op]); the laser-ranging community has distributed exactly such a one-number time bias per satellite for decades `[documentation]` ([OR §3][r-or]); and the form is accurate to 0.004 Hz for δt = 1 s when the rate is taken at the mid-point `[derived]` ([ES §7.1][r-es]). The count is small: about 5.5 × 10³ hypotheses for δt within ±0.4 s and f₀ within ±500 Hz, against about 7.6 × 10⁸ per word for a blind search of offset, rate and curvature `[derived]` ([ES §7.4][r-es]). Widening δt to ±13 s, the severe week-old case at 500 km, multiplies the count by about 33 at the same step, to about 1.8 × 10⁵, which is between three and four orders of magnitude below the blind search (*derived here*; five orders is the ratio before widening). At that width the shifted curve itself has to be evaluated: the linear form is good to 0.004 Hz only near δt = 1 s and to 0.11 Hz at 3 s `[derived]` ([ES §7.1][r-es]). Hypothesis count moves the detection threshold by only about 0.5 dB per tenfold increase `[derived]` ([ES §2][r-es]).
- *Rests on.* The shape of the predicted curve being right, so that only its timing is wrong. Cross-track and height errors, both hops together, the ionosphere and a drifting translation oscillator were not computed as residuals ([note 65][n65]). No source fits this form to a communications signal ([ES §7.2][r-es]).
- *Could go wrong.* One word cannot separate δt from f₀: over 13 s near closest approach they are correlated at +1.0000, and inside ±30 s of closest approach the time-bias uncertainty is 12 to 350 times worse than over a full pass `[derived]` ([note 65][n65]). So this structure pays only when words are combined or tracked across minutes. A slow drift of the translation oscillator is nearly indistinguishable from a cross-track or height error ([OR §1.2][r-or]), and with δt of many seconds the neglected terms may no longer be small.

**C3. Track across words, with the full search kept alive.** After a decode, or a strong detection, the estimates of f₀, δt and drift are carried to the next word and the search narrows around them.

- *Supports.* Deep-space practice is this pattern: hypothesise, transform, pick the peak, then track with a reduced search, and process recordings in both time directions `[documentation]` ([ES §4][r-es]). A beacon, where one exists, can feed the same tracker without any traffic ([note 70][n70]).
- *Rests on.* Enough successful detections in a pass, which the link level may not grant.
- *Could go wrong.* The deep-space precedent transfers only in part: that link tracked a residual carrier holding about half the power and used 10 s tones, while the modem has no carrier and 18 to 28 dB less energy per tone at the same C/N0 `[derived]`, so the transfer is `[review inference]` ([ES §4.5][r-es]). A wrong carried estimate is how a tracker turns a modest loss into a drastic failure, the outcome the project wants designed out. The usual guard is to keep evaluating the wide hypothesis set regardless and to let the tracker only reorder or weight it. Whether that keeps the cost acceptable was not studied. A deep fade of several seconds, common on the spinning satellites, breaks any tracker that assumes continuity.

**C4. Combine weak copies along each hypothesised trajectory across the pass.** For a signal below the single-word threshold, copies spread over minutes are summed non-coherently, each hypothesis of (δt, f₀) saying where every copy should lie in frequency.

- *Supports.* This is where the per-pass model earns its keep: independent per-word searches cannot tie weak copies together, and a shared pair of parameters can. It is the same operation as the hypothesis transform across gathered tone values that the project already prefers ([note 65][n65]).
- *Rests on.* f₀ and δt staying constant over the combining time, and the link granting enough energy within one pass of 10 to 20 minutes. Non-coherent combining has its own loss: the Mars tone detector's 200 summed cells needed about 7 dB more energy than one coherent cell `[derived]` ([ES summary][r-es]); that detector had 10 s tones and a residual carrier, which the modem does not ([ES §4.5][r-es]).
- *Could go wrong.* One FUNcube telemetry beacon drifted about 600 Hz down in one sunlit pass and 800 Hz up in one eclipse pass `[measured]` (one satellite, two passes, 2013), with sudden steps of 1.0 to 1.5 kHz also reported `[operator report]` ([OR §5.3][r-or]); a constant-f₀ model would fail on such a satellite if its passband moves as its telemetry beacon did. Fades remove copies in clusters, not at random.

**Timing in all four.** The predicted delay changes by up to 24 µs per second one-way, and by 6 to 10 ms between the horizon and closest approach, up to about twice that through a transponder `[derived]`, `[review inference]` ([ES §8][r-es]). Inside a word that is negligible for 64 to 160 ms tones. Across a pass it is 40 to 120 % of a 16 ms tone, so timing carried from word to word needs the predicted delay, which the same orbit data supplies. The ±24 to ±48 ppm time scaling lies inside the application's ±100 ppm sample-clock allowance but shares it with the sound cards ([note 65][n65]).

## D. Reducing the unknowns before and during a pass

These are the user's four routes read as things software could do. [Note 70][n70] sets each against the evidence.

**D1. Make the prediction as good as its inputs allow (route 1).**

- Elements in the OMM form with nine-digit catalogue numbers, since five-digit numbers ran out on 11 July 2026 and three objects in the amateur group already cannot be written as classic two-line elements `[documentation]`, `[measured]` ([note 85][n85]).
- A full SGP4 propagator with its output frame handled correctly and a WGS-84 station position. A spherical-Earth station position alone is worth 82 to 324 Hz at 435 MHz, and treating the propagator's frame as J2000 misplaces things by up to about 40 km in 2026 `[derived]` ([SW §3][r-sw]; [OP summary][r-op]).
- A position from GNSS or a ten-character locator. A six-character locator costs 0.46 to 0.73 s, as much as days of element age `[derived]` ([OP summary][r-op]).
- A clock whose quality is shown to the operator. No tracking program examined displays it ([SW §10][r-sw]). Sources disagree on network-time accuracy by two orders of magnitude, 1 ms to 100 ms `[documentation]` ([IC §8][r-ic]).
- The element age shown with the timing-error range it implies for the satellite's height class ([note 20][n20]), and a warning when geomagnetic activity has been high since the element epoch. The storm case is the one that cannot be planned for ([OP §3][r-op]).
- *Could go wrong.* All of this bounds δt; none of it touches f₀. With everything done well the remaining δt is still 0.15 to 0.65 s for elements under a day old, which is 8 to 104 Hz at closest approach ([note 80][n80]).

**D2. Carry two per-satellite corrections, each with its age: a translation offset and a time bias.** This is the plainest reading of "an editable text box to paste the latest corrections".

- *Supports.* Tracking programs already carry a per-satellite frequency calibration that operators set by ear on their own downlink; one circulated file implies translation sums 1.5 kHz above nominal for FO-29 and 1.7 kHz for AO-7 mode B `[derived]` (one operator, one file, 2018; the figures include that operator's own radio error) ([SW §7][r-sw]). A second operator's 2018 file gives +1.0 kHz for FO-29 ([note 85][n85]). The laser-ranging time bias is the precedent for the second number, published with its age and refreshed from whichever station observed last `[documentation]` ([OR §3][r-or]).
- *Rests on.* The corrections staying valid. A time bias ages at the element-error growth rate: roughly a day at 450 to 600 km in quiet conditions, a week or more above 1,200 km, hours in a storm `[review inference]` ([OP implications][r-op]). A translation offset is good for months on a stable satellite and minutes on a thermally drifting one ([note 85][n85]).
- *Could go wrong.* A time bias measured at one station contains that station's own clock, latency and position error, which cannot be told from orbit error ([OR §5.6][r-or]). A translation offset measured on a station's own returned signal contains that station's reference error multiplied by the sum of the two bands, 291 Hz at ±0.5 ppm `[derived]` ([IC summary][r-ic]). Shared without care, a correction spreads one station's errors to everyone who pastes it. Among amateurs the idea exists as a proposal only: measure δt from the beacon, or from a strong carrier sent through the transponder, and publish it as a correction to the elements, valid for hours worldwide `[operator report; proposed, not implemented]` ([DC §9.2][r-dc]). No working exchange of such corrections was found ([OR limits][r-or]).

**D3. Measure the beacon while not transmitting (route 2).** Receive-only, so it costs the satellite and its users nothing.

- *Supports.* A whole pass of even coarse beacon measurements bounds the time bias well below 0.1 s in the random-error sense, and thermal noise is not the limit: about 0.01 Hz in one second at 30 dB-Hz `[derived]` ([OR §5][r-or]). That is a calculated bound. Published amateur fits leave 15 to 220 Hz RMS `[operator report]`, the gap being modulation, manual point picking, oscillator behaviour and time tagging, and no published example was found that reaches ±0.1 s from an amateur beacon with a stated reference ([OR summary][r-or]; [OR §5.5][r-or]). The beacon's amplitude record also shows the current rotation period, fade depth and scintillation state of the downlink ([PF implications][r-pf]).
- *Rests on.* A beacon, and station time tagging trusted to a few tens of milliseconds ([OR §5.6][r-or]). RS-44 and QO-100 are the only transponders that are on all the time and have a working beacon; AO-73's BPSK beacon is continuous but its transponder runs only in eclipse, AO-7's telemetry is keyed and in sunlight only, and JO-97 has none ([LT summary][r-lt]; [LT §6][r-lt]). RS-44's is keyed CW about every 10 s, so the carrier is present in bursts.
- *Could go wrong.* The beacon gives the curve's timing, not f₀, unless beacon and transponder derive from one oscillator. That is not established for any satellite ([OR limits][r-or]). One FO-29 pass is suggestive: beacon and transponded signal drifted in the ratio 1.306 against 1.335 expected for a shared oscillator `[measured]` (one pass) ([DC §9.2][r-dc]). RS-44's corrected beacon deviated by 200 to 350 Hz over two passes `[measured]`, unexplained ([DC §6.1][r-dc]). Its absolute frequency contains the station's own reference error. Half a pass does not separate δt from the beacon's rest frequency unless that frequency is already known to a few hertz ([OR §5.4][r-or]), so one pass mostly helps the next. Scaling a 70 cm beacon measurement to a 2 m uplink mis-scales the ionospheric part by 0.2 to 4 Hz `[derived]` ([PF implications][r-pf]).

**D4. Sound the transponder with the station's own signal, sparingly (route 3).**

- *Supports.* The station's own returned signal is the only documented way to fix the uplink offset, and it gives f₀ directly ([DC implications][r-dc]; [OR §6][r-or]). No special "radar" waveform seems needed: a word of the modem is a known signal, and thermal noise would permit a probe far below normal signal levels `[review inference]` ([OR implications][r-or]; [ES implications][r-es]). Delay adds what Doppler lacks early in a pass: one range good to 1 km gives the time bias to 0.14 to 0.44 s `[derived]` ([OR §6.4][r-or]). The timing part of what it measures ages slowly on the high satellites ([note 20][n20]), so for timing a probe could be rare. How often the constant f₀ would have to be re-measured is unknown until RS-44's translation stability has been measured: on another satellite a beacon moved 600 to 800 Hz within a pass ([OR §5.3][r-or]). No source gives a probing interval; any figure would be this note's guess.
- *Rests on.* A second receive path and enough isolation (B4). For ranging, the station's own loop delay calibrated to tens of microseconds; one 48 kHz audio sample of unknown latency is 3.1 km `[derived]` ([OR §6][r-or]).
- *Could go wrong.* The zero crossing of the returned Doppler cannot separate timing from oscillator offset: 100 Hz of offset mimics 1.7 s at 800 km `[derived]` ([DK implications][r-dk]); the shape near the steepest part can, which needs a probe spread over the pass, not one burst. A short probe can fall wholly inside a rotation null ([PF implications][r-pf]). There is no documented precedent or written guidance for user probes on a low-orbit amateur transponder, and the etiquette that exists asks for short, narrow, low-power, monitored transmissions ([OR §7][r-or]).

**D5. Use other users' signals (route 4).** Unsupported by any demonstration on a linear transponder. Each signal has an unknown offset and tuning history ([OR §8][r-or]). It may serve to confirm that the transponder is on and roughly where its passband sits. Nothing found supports relying on it for δt or f₀.

**D6. Learn from decodes.** Every decoded word yields an offset and a drift for one sender. Over several senders the common part would estimate the satellite's f₀ and δt and the remainder each sender's own error; that split is this note's inference, the review supporting only that decodes sample the curve as a beacon does. No precedent was found ([OR §9][r-or]). It inherits C3's risk, and it cannot begin until something has been decoded.

## E. Choosing the profile by configuration

The project prefers to serve an unusual path by receiver attempts and existing configuration before any new transmit format. The evidence bears on four existing choices.

- **Tone length against residual drift.** Movement across a 32-tone word, in tone spacings, is 32 × drift × T² for tone length T. The timing error that moves a word half a spacing at closest approach of a 500 km overhead pass at 435.1 MHz is 0.30 s for 160 ms tones, 1.9 s for 64 ms, 7.5 s for 32 ms and 30 s for 16 ms; on the RS-44-like example 2.2 s, 14 s, 55 s and 222 s `[modelled]` ([budget Table B][calc-rb]). Short tones make an offset-only search sufficient where long tones need a drift search.
- **Tone spacing against Doppler spread.** The application's planning rule is spacing of at least twice the declared Doppler width `[documentation]` ([MM][r-mm]). Quiet mid-latitude paths contribute under 0.1 Hz `[review inference]` (no measurement of the time scale was found). Disturbed auroral and equatorial paths reach 3 to 9 Hz one-sigma at 137 to 150 MHz and about 2 Hz at 400 to 436 MHz `[measured]`, and those are 2 m uplink numbers for RS-44 ([PF implications][r-pf]). The application's declared width is the full two-sigma width, so the worst measured equatorial cases are widths of about 10 to 19 Hz at 2 m and 3 to 4 Hz at 70 cm, and the rule then asks for 31.25 Hz spacing or wider at 2 m (*derived here*: twice the width) ([note 40][n40]). The spread list has no satellite entry, and its VHF and UHF presets assume 0.1 Hz `[documentation]` ([MM §4][r-mm]). The 6.25 Hz lattice is a quiet-path choice.
- **Tone length against fade duration.** Measured fades on one severely disturbed pass lasted 50 to 80 ms, and the measured decorrelation floor is 24 ms `[measured]` ([PF summary][r-pf]). In such conditions a 160 ms tone is not coherent for its length.
- **Copies against nulls.** Rotation nulls recur every 1 to 8 s on the fast spinners, comparable with one word; ground-reflection fades last tens of seconds at low elevation `[derived]` ([PF summary][r-pf]). Copies help only if spread over more than one fade and not at multiples of the rotation period.

What this costs. For a 160 ms tone the energy ratio per tone is C/N0 less 8.0 dB; a 16 ms tone has 10 dB less energy, to be recovered by combining more of them non-coherently, with a combining loss ([LB §7][r-lb]; [ES summary][r-es]). The repository has no per-profile threshold table, only a provisional 17.4 dB-Hz for one copy of the reference profile ([MM §6][r-mm]), so no loss in this note can yet be turned into a margin. A narrow tone pool also serves B2 (less passband needed) and occupies less of a shared transponder; frequency hopping across a wide pool does the opposite.

## F. The transponder's sense and the agreed channel

- **Inversion.** All the low-orbit transponders in use invert, apart from AO-7's mode A ([LT §2][r-lt]). The audio spectrum arrives mirrored. Operators' convention of lower sideband up and upper sideband down restores it; a software mirror would do the same. The guide contains no statement on transponder inversion ([MM gaps][r-mm]). Under inversion the sign of every uplink-side error reverses at the receiver, which matters to any tracker and to any shared correction.
- **Two frequencies.** The application has one RF shift and a static "Fixed Doppler" calculator for one constant radial velocity `[documentation]` ([MM §4][r-mm]). A transponder needs an uplink and a downlink, tied by the nominal translation and the calibration of D2.
- **A channel is a frequency at the satellite.** Both stations compute their dial settings from it, their own predicted Doppler and the calibration. Where in a passband such a channel should sit is not something the sources settle: QO-100 has band-plan segments for narrow data modes; no equivalent was found for the low-orbit transponders ([note 30][n30]; [note 50][n50]). That is a matter for the satellite's operators and coordinators, not for software.
- **What the tab would then set.** Selecting a satellite would fix the two bands, the sense, the sideband, the tone pool and the declared residual bounds, which is the user's picture of Console dropdowns greyed out and configured from the satellite tab ([note 85][n85]).

## G. Level, courtesy and rules, as limits on what software should do

- **Level.** The uplink power that equals the pedestal is 3 to 150 mW EIRP on a 2 m uplink and 17 to 670 mW on a 70 cm uplink, for assumed satellite receivers (600 to 3,000 K, a 0 dBi satellite antenna, 2.4 kHz, 1,000 to 4,000 km) `[derived]` ([LB §7][r-lb]). The review gives ±6 dB as a fair uncertainty, more on a 145 MHz uplink, and one cross-check against operators' reports suggests the model is optimistic by 2 to 13 dB, so the real figures may be several times higher `[review inference]`. The IC-7100's minimum is 2 W by specification, 1.4 and 0.9 W measured `[measured]` (one unit) ([IC §1][r-ic]). Operating near or below the pedestal therefore needs an attenuator or reduced audio drive, and knowing the level actually reached needs either the station's own downlink (a second receiver) or a computed estimate. Path loss swings 10 to 12 dB over a pass ([PF §9.3][r-pf]); reducing power as the predicted range shortens would hold the level at the satellite roughly constant. That is an option with no precedent cited in the reviews.
- **The central trade** is in [note 50][n50] and [note 80][n80]: a signal others cannot hear arrives at an omnidirectional station at −3 to 16 dB-Hz, at or below the reference profile's provisional threshold. Software cannot repeal it; it can only make the choice visible.
- **Rules, described and not advised** ([note 50][n50]; [LB §8][r-lb]). In the United States the rule that authorises automatically controlled digital stations expressly does not apply to an Earth station; one-way transmissions are limited to listed categories; identification must be in CW, phone or certain other forms; and messages encoded to obscure meaning are prohibited `[standard]`. The modem always applies encryption, with a built-in Public Amateur key or a keyfile, and has no callsign field without Helper `[documentation]` ([MM §7][r-mm]); the link-budget review's regulatory paragraph was written as if the encryption were optional. How a published built-in key stands under those rules is a regulatory question the reviews describe and do not answer. FO-29's licence excludes data modes; QO-100's guidelines exclude unattended stations outside emergencies and require full duplex `[documentation]` ([note 30][n30]). For every linear transponder the IARU Region 1 handbook encourages users not to transmit unless they can monitor their own signal `[standard]`, which a single half-duplex transceiver cannot do ([LB §5][r-lb]; [LB implications][r-lb]). AO-7's mode B uplink at 432.1 MHz lies outside the present 435–438 MHz satellite segment, and United States operation relies on a 1974 waiver `[documentation]` ([LT §3][r-lt]).
- **What an implementation could do about it**: hold per-satellite restriction flags and refuse to transmit where the operator's terms exclude the mode; require an attending operator for transmission; show the estimated level relative to the pedestal. Whether a paging-like one-way service through these satellites is permissible where the user operates is outside what software or this research can decide.

## H. Four illustrations of how options combine

These are sketches to show dependencies. None is recommended over another, and each inherits every caveat above.

1. **Listen first: no transmissions.** Elements, propagator, position and clock (D1); a receive-only recording of RS-44's beacon and passband over several passes (D3), on the IC-7100 or a second receiver. It yields the timing error of public elements on the day, the beacon's stability, the pedestal's level at the omni antenna, the rotation fades, and how busy the passband is. It costs the satellite nothing and answers most of [note 80's open questions][n80]. It tests none of the modem.
2. **A minimal attended link through RS-44 with one IC-7100 at each end.** A1, B2 with a narrow pool, C1 with short tones and a declared bound, f₀ found the first time by a wide search and then carried (D2). It needs the bench measurements of section I first, and it cannot know its own level at the satellite. Transmitting without hearing one's own downlink also runs against the IARU Region 1 recommendation ([LB §5][r-lb]), which is the main stated objection to this sketch.
3. **The same with a second receiver.** Adds B4, D4 and control of level relative to the pedestal. It is the smallest arrangement in which "not noticeable" can be checked instead of assumed.
4. **A sub-pedestal link collected across a pass.** A1, B2 or B5, C2 with C4. It is the only sketch aimed at the user's "does not noticeably occupy the satellite", and it rests on the most that is unmeasured: constancy of f₀ and δt over minutes, fade statistics, and a threshold the repository does not yet state.

## I. What should be measured before any of this is believed

In rising order of cost. Nothing in the first three needs a transmission through a satellite.

1. **On the bench, an IC-7100 into a dummy load and a second receiver:** what happens at a frequency step in receive and in transmit (phase, muting, transient, delay from command to effect); whether frequency writes are accepted while transmitting; audio and command latency; reference offset and drift at 145 and 435 MHz at minimum power, including warm-up. All are listed as unknown in the hardware review ([IC limits][r-ic]).
2. **Receive-only on RS-44**, as in sketch 1.
3. **In the native stack, by replay:** a simulated pass with the predicted curve, a timing error, a constant offset, a slow drift, rotation fades and a pedestal, through the application's existing channel-model path and under its rules for abbreviated, predeclared tests. That would show whether the existing drift search survives fading (C1) and what a (δt, f₀) transform costs (C2, C4).
4. **Only then on the air**, attended, at low level, on a satellite whose operators permit the mode.

## J. Where better implementations might be found

This pass did not look everywhere, and the shared search allowance ran out before several planned searches ([README][readme]). Directions it did not examine or only touched:

- **A different receiver structure.** Product-type estimators and chirp transforms trade threshold for speed (about 8 to 13 dB worse than an exhaustive search in integrated terms `[review inference]`, [ES §3][r-es]); a hybrid that uses them only to seed an exhaustive stage was not considered. Acquisition methods from satellite navigation, Argos, Kinéis and Cospas-Sarsat were not reached.
- **A brute-force receiver with no prediction.** The review only counts the blind hypotheses, 7.6 × 10⁸ per word; reading that count as an outer loop that a transform could replace is this note's framing `[review inference]`. On the project's preferred accelerators a transform of that size may be affordable, at a threshold penalty put at up to about 2.5 dB ([ES §7.4][r-es]). It still could not correct a sender's uplink without the sender's position, and the uncorrected signal would still walk through other users.
- **A transmit format that cancels a common offset**, for example information carried in differences between successive tones, or chirped symbols as in LoRa, which is stated to tolerate an offset of a quarter of its bandwidth `[documentation, second-hand]` ([ES §5][r-es]). These change the transmit format, against the stated preference, and were not evaluated.
- **A known reference accompanying the data.** The repository's rule constrains this: the receiver must acquire and track its own timing from DATA with Helper off or on, and Helper may assist frequency and phase but must not replace an independent DATA decision ([appraisal][helper-rule]); a pilot sent through the transponder would also add to the occupancy the user wants to avoid.
- **Timing error from other people's observations.** A network of receiving stations already records passes of these satellites with stored element sets `[documentation]` ([DC §4][r-dc]). A time bias derived from such records and published per satellite would be the amateur counterpart of the laser-ranging service. No source tabulates residuals across that network, and this idea was not examined.
- **A satellite built to make this easy.** For the simple transponder satellites the project's future-work notes imagine, three choices would remove most of the problem at the source `[review inference]`: a beacon derived from the same oscillator as the translation, so that route 2 yields f₀; lower bands, where every Doppler figure shrinks in proportion (on AO-7's orbit the 2 m to 10 m mode shows 16.7 Hz/s where the 70 cm to 2 m mode shows 27 Hz/s looped and 41 Hz/s between two stations) `[derived]` ([DK §6][r-dk]); and height, since a 5,800 km orbit shows 3.9 Hz/s at 435 MHz `[modelled]` ([kinematics][calc-dk]). A low-perigee orbit does the opposite at perigee ([note 80][n80]).
- **Things nobody has published.** No omnidirectional digital contact through a linear transponder, no user sounding of a low-orbit transponder, and no shared text corrections were found. Absence from these sources is not evidence that nobody has done them.

## What this note does not establish

- **That any option works.** Nothing here has been implemented, simulated in the native stack, or tried on the air.
- **A ranking.** The options are not ordered by merit, and the sketches in section H are not candidates.
- **Costs.** Hypothesis counts are not processing costs, and no backlog or throughput figure exists for a residual search in this application ([note 65][n65]).
- **Thresholds or margins.** The repository has no per-profile C/N0 table, and the link-budget model's absolute level is uncertain by more than 10 dB ([note 50][n50]).
- **Permission.** Whether an attended or unattended paging-like service through any of these satellites is allowed where the user operates, and acceptable to the satellites' operators, is not decided by anything here.
- **Completeness.** Section J lists directions not examined; there are surely others.

## Open questions

1. How does an IC-7100 behave at a frequency step, and what is its audio-to-antenna latency? (Decides between B1, B2 and B3.)
2. What are f₀ and its stability for RS-44, and does the beacon share the translation oscillator? (Decides how much D2, D3 and D4 can deliver, and whether C2 and C4 hold.)
3. What is left after the best (δt, f₀) fit for real element sets on both hops? (Decides whether C2 needs a third parameter.)
4. Does the existing drift search hold up when the signal fades every few seconds? (Decides whether C1 is enough for a first link.)
5. What threshold does each profile need for a ten-bit word, and what do short tones with more copies cost against long tones with a drift search? (Decides section E.)
6. How well does an omnidirectional station hear RS-44's pedestal, and what uplink power sits at it? (Decides whether the "unnoticeable" aim is reachable at all.)
7. Which convention should place a narrow data channel in a low-orbit passband, and who agrees it?
8. Can a time bias and a translation offset be shared between stations without spreading one station's clock and reference errors?

[readme]: README.md
[calc]: calc/README.md
[calc-rb]: calc/residual_budget_by_situation.out.txt
[calc-dk]: calc/doppler_pass_kinematics.out.txt
[calc-tl]: calc/tone_loss_under_residual_doppler.out.txt
[r-mm]: reviews/review-matrix-modem-repository-context.md
[r-dc]: reviews/review-doppler-compensation-practice.md
[r-dk]: reviews/review-doppler-kinematics.md
[r-es]: reviews/review-doppler-estimation-signal-processing.md
[r-or]: reviews/review-orbit-refinement-from-measurements.md
[r-op]: reviews/review-orbit-prediction-accuracy.md
[r-lt]: reviews/review-linear-transponder-satellites.md
[r-lb]: reviews/review-link-budget-and-operating-rules.md
[r-pf]: reviews/review-propagation-fading-scintillation.md
[r-ic]: reviews/review-ic7100-and-station-hardware.md
[r-sw]: reviews/review-software-and-data-sources.md
[n10]: 10-doppler-over-a-pass.md
[n20]: 20-orbit-prediction-and-timing-error.md
[n30]: 30-satellites-and-transponders.md
[n40]: 40-propagation-fading-and-noise.md
[n50]: 50-link-budget-coexistence-and-rules.md
[n60]: 60-station-radio-clock-and-control.md
[n65]: 65-receiving-under-residual-doppler.md
[n70]: 70-compensation-routes-against-the-evidence.md
[n80]: 80-situations-moderate-to-worst.md
[n85]: 85-satellite-tab-data-and-software.md
[helper-rule]: ../../../_appraisal/matrixModem-FSK.md#independent-data-acquisition-and-helper-assistance

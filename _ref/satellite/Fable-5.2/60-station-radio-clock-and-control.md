# The station: an IC-7100, its tuning steps, its clock and its limits

17 December 2026 · synthesis of evidence reviews (manuals, a service manual, two laboratory reports of one unit each, source code, operator reports) and one theoretical calculation · research only: no modem code changed

The Icom IC-7100 is a single-receiver, half-duplex radio with no satellite mode. It can send a word or receive one, which is what a one-way paging-like link needs. It cannot hear its own signal through a low-orbit transponder: its receiver takes 30 ms to recover (one unit) and the echo ends 3 to 31 ms after the transmission. Its reference adds a fixed offset of up to ±73 Hz at 145.9 MHz and ±218 Hz at 435.1 MHz at the specification limit, and it has no external reference input. Its frequency comes from a direct digital synthesiser (DDS) and multipliers with no phase-locked loop (PLL), so a small step has no lock time. Whether a step keeps phase, mutes the receiver or disturbs the transmitted signal has not been measured by anyone the reviews found. That decides whether tuning the radio in steps inside a tone costs 0.6 dB or less (phase kept, steps every 0.1 s or faster; under 0.1 dB at the slower of the two rates computed) or 3 to 23 dB (phase random). Existing tracking programs step the radio one to ten times a second; professional systems keep phase continuous or freeze the correction inside a transmission. Command latency, audio latency and computer-clock error all act as timing error (δt, the amount by which the predicted Doppler curve is early or late), worth 5 to 16 Hz per 0.1 s at 435.1 MHz. Nothing here was tested on a radio.

Sources: the [station-hardware][hw] and [compensation-practice][prac] reviews in full, parts of the [software][sw-11] and [repository][repo] reviews, and the theoretical [tone-loss][tone] and [kinematics][kin] outputs. The reference's warm-up and transmit drift is in [the oscillator note][osc] and is not repeated.

## How to read the figures

- **Evidence kinds.** `[documentation]` is a manual, the service manual, a datasheet or source code. `[measured]` on the radio means one of two laboratory reports of one unit each: the ARRL Lab ([QST, July 2014][qst]) and [AB4OJ][ab4oj]. Neither measured frequency accuracy, drift or latency. `[operator report]` is an individual's account. `[derived]` is a review script's arithmetic; "derived here" is this note's. `[modelled]` marks the theoretical calculations.
- **Rates.** The reviews' Doppler rates use simpler geometry than the calculations: at 400 km overhead near 435 MHz the hardware review has 214 Hz/s where the calculation has 185 Hz/s, and its 300 Hz/s upper figure is reached only by elliptical examples that no amateur transponder flies. This note converts with the [kinematics output][kin] `[modelled]`: 159 Hz/s (500 km overhead) and 53 Hz/s (highest RS-44-like pass) at 435.1 MHz, a third of each at 145.9 MHz. [Note 10][n10] explains the differences.
- **Terms.** CI-V is Icom's serial control protocol. A VFO is one of the radio's two tuning registers; split receives on one and transmits on the other.

## The radio as documented and as measured

| Item | Manual or service manual `[documentation]` | Laboratory `[measured]`, one unit each |
|---|---|---|
| Transmit bands | 1.8–54, 144–148 and 430–450 MHz (US version) | As specified (ARRL) |
| Power, 144 / 430 MHz | 2–50 W / 2–35 W | 1.4–44 W / 0.9–33 W (ARRL) |
| Frequency stability | Under ±0.5 ppm from 5 minutes after power-on, 0 to +50 °C, stated for 430 MHz | Not measured |
| Service adjustment | Within ±30 Hz transmitting on 440 MHz: ±0.068 ppm `[derived]` | — |
| User adjustment | "REF Adjust", 0–100 %; step in hertz not found | — |
| External reference input | None in the basic manual, settings list or service manual | — |
| Noise figure, preamplifier off / on | Not specified | 13 / 4 dB at 144 MHz, 15 / 4 dB at 432 MHz (ARRL); 13.7 / 4.7 and 16 / 5 dB (AB4OJ) |
| SSB passband | 2.4 kHz filter | Receive −6 dB at 90 and 2895 Hz (ARRL); transmit through USB 73–2960 Hz at the WIDE setting, 236–2733 Hz at MID and 449–2540 Hz at NAR (AB4OJ) |
| Turnaround, SSB, same band | Not specified | Transmit to receive 30 ms; receive to transmit 22 ms (ARRL) |
| Supply current | 22 A at 100 W; 1.2 A receiving | 4.7 A at minimum RF output; 0.87 A receiving (ARRL) |

From [section 1 of the hardware review][hw-1], which read the [basic manual][basic] and the [service manual][sm].

**The reference error in hertz** `[derived]` ([script output][hw-out]):

| Reference error | 145.9 MHz | 435.1 MHz | Loop or link, 145.9/435.1 MHz transponder |
|---|---|---|---|
| ±0.5 ppm (specification) | ±73 Hz | ±218 Hz | ±291 Hz |
| ±0.068 ppm (service tolerance) | ±10 Hz | ±30 Hz | ±40 Hz (derived here: 0.068 ppm × 581.0 MHz) |

- **Loop and link.** A station's own signal returned through an inverting transponder shows its fractional error times the sum of the two frequencies; through a non-inverting one, the difference, ±145 Hz. Every V/U and U/V transponder in [AMSAT's table of 31 October 2026][amsat-linear] is inverting `[documentation]`. On a link, two ±0.5 ppm stations can differ by 73 + 218 = 291 Hz. The translation oscillator adds its own error ([note 30][n30]).
- **Conditions.** The clause starts five minutes after power-on and covers 0 to +50 °C; the radio operates from −10 to +60 °C `[documentation]`. Nothing found says how long a service setting holds.
- **Heat at minimum power.** Keyed at minimum RF output the radio draws 4.7 A against 0.87 A receiving, about 51 W more heat `[derived from measured currents]`. Low power therefore does not remove transmit heating of the reference. The [oscillator note][osc] gives what this class then does. The hardware review converts its key-down figures to 0.44–0.68 Hz/s at 435.6 MHz `[derived]`, from one IC-705; no IC-7100 key-down trace exists. That is 150 to 450 times slower than the review's Doppler rates, so the offset matters more here than the slew ([section 3][hw-3]).
- **Audio codec on its own clock.** The USB codec (PCM2901E) records at a rate set by its own 12 MHz source, specified only to ±500 ppm, and plays at the computer's USB rate. Neither is tied to the radio's reference `[documentation]` ([datasheet][pcm2901]). At 500 ppm a 2800 Hz tone moves 1.4 Hz `[derived]`. The fitted crystal's tolerance was not found. The modem allows ±100 ppm `[documentation]` ([repository review][repo-5]).
- **The planner's allowances** `[documentation]` ([repository review][repo-3]). This class is 1 ppm pairwise with 4.0 ppb/s of slew in Auto: 0.58 Hz/s at 144 MHz and 1.8 Hz/s at 450 MHz. The reviewer found two research notes still carrying an older table (0.33, 1.0 and 8.3 ppb/s against the code's 1.0, 4.0 and 16.7) and advises using the code ([gap 1][repo-gaps]). The oscillator note cited here states the older values too (this note's reading of that file).

## One receiver, half duplex, no satellite mode

"Satellite" does not occur in the basic manual, the service manual or either laboratory report `[documentation]`. Transmit and receive on 144 and 430 MHz share one first mixer and local oscillator, so the radio cannot do both at once `[review inference from documentation]` ([section 4][hw-4]). The software review had left this open ([section 11][sw-11]); the service manual settles it.

| Event | Figure | Label |
|---|---|---|
| Push-to-talk release to 50 % receive audio, same band | 30 ms | `[measured]`, ARRL |
| Cross-band turnaround (receive 435 MHz, transmit 145 MHz) | Not found | — |
| Round trip of own signal, overhead, 400 / 800 / 1500 km | 2.7 / 5.3 / 10 ms | `[derived]` |
| Round trip, satellite at the horizon | 15 / 22 / 31 ms | `[derived]` |

The echo is over before the receiver is listening, except marginally at the horizon of the highest satellites `[review inference]` ([section 5][hw-5]). Transponder delay is not included. The practice review's 3 to 20 ms is the same quantity for slant ranges of 500 to 3000 km.

**Cross-band split.** The manual describes split with VFO A receiving and VFO B transmitting, with an example inside one band `[documentation, third-party transcription]`. That the VFOs may sit on different bands is implied by operators' satellite use and by predecessor radios, not stated on the pages opened. No detailed first-hand account of an IC-7100 on a linear transponder was opened.

**Setting the other VFO.** Command 05 writes the selected VFO, 07 selects or exchanges VFOs, and 25 and 26 address the unselected VFO directly. The 2013 manual's table, as transcribed, ends at command 20. [Hamlib's source][hamlib-icom] says newer IC-7100 firmware implements 25 and 26 and [probes for them][hamlib-7100]; [wfview][wfview] lists both as writable; [flrig][flrig] does not use them `[documentation]`. The firmware version that added them was not found. Without them, software exchanges VFOs, writes and exchanges back, which on an IC-910 interrupted reception for a fraction of a second each time `[operator report, different radio]`.

**Changing frequency while transmitting.** The evidence is two mailing-list posts and one code path.

- An [AMSAT-BB post of 16 November 2019][bb-2019-11] says SatPC32 does change an IC-7100's transmit frequency during transmission `[operator report]`.
- An [AMSAT-BB post of 3 September 2019][bb-2019-09], written from IC-910H experience with 20 Hz steps, says Icom radios accept it and adds that a friend earned a satellite award with an IC-7100 `[operator report]`. The practice review reads that as showing the radio is usable, "not that it retunes cleanly during transmit" ([section 5.3][prac-53]).
- [Gpredict's half-duplex mode][gpredict] writes the uplink frequency once per cycle while push-to-talk is on `[documentation: source, read by summary]`. That shows what a program sends, not what the radio does.

The manual pages opened are silent. WSJT-X's non-exhaustive list of radios known to accept such changes omits the IC-7100 `[documentation]`. Whether a write to the unselected VFO is accepted while keyed is not established.

## How the synthesiser makes a step, and what is unmeasured

The service manual gives the chain `[documentation]` ([section 2][hw-2]). One 41.344 MHz reference (Icom part CR-932) is multiplied by nine to clock an AD9951 DDS, whose output is doubled twice for 144 MHz and three times for 430 MHz to make the first local oscillator. A second DDS (AD9837) makes the third. No PLL appears, though the research brief had expected one.

The rest is inference from the architecture `[review inference]`:

- **No lock time** on a small step.
- **A 1 Hz step may be two updates.** The first oscillator's own step is 0.35 Hz at 144 MHz and 0.69 Hz at 430 MHz `[derived; DDS word lengths recalled, datasheets not opened]`, so the third oscillator or the signal processor completes each 1 Hz step. The two DDS devices have separate strobe lines `[documentation]`.
- **Phase continuity is undetermined.** It depends on whether the firmware clears the DDS phase accumulator at an update.
- **A band change is a different event.** It switches multiplier path, filter and front end; a step inside 144–148 MHz changes none.

Neither review found a manufacturer statement or a measurement of phase, receiver muting, transmitted transient or command-to-effect time at a step, for this or any Icom, Yaesu or Kenwood radio ([section 5.3][prac-53]).

This decides whether stepped tuning inside a tone is harmless or destructive. [Table 4 of the tone-loss calculation][tone] `[modelled]` gives the loss of one tone's energy when a Doppler slope is removed by a step every τ seconds: (a) with phase kept across each step, (b) with phase random after each step.

| Doppler rate | τ (step size) | 160 ms tone, (a) | 160 ms tone, (b) | 1.28 s tone, (a) | 1.28 s tone, (b) |
|---|---|---:|---:|---:|---:|
| 53 Hz/s | 0.02 s (1.06 Hz) | 0.00 dB | 9.3 dB | 0.00 dB | 17.8 dB |
| 53 Hz/s | 0.1 s (5.3 Hz) | 0.05 | 3.3 | 0.07 | 11.4 |
| 53 Hz/s | 1 s (53 Hz) | 30.8 | 9.2 | 12.4 | 18.3 |
| 160 Hz/s | 0.02 s (3.2 Hz) | 0.00 | 9.0 | 0.00 | 17.9 |
| 160 Hz/s | 0.1 s (16 Hz) | 0.48 | 3.8 | 0.61 | 12.1 |
| 160 Hz/s | 0.25 s (40 Hz) | 15.1 | 8.1 | 8.6 | 15.9 |
| 160 Hz/s | 1 s (160 Hz) | 34.3 | 14.0 | 18.0 | 23.3 |

The two rates are close to the largest for the 500 km example at 145.9 and at 435.1 MHz.

- **If phase is kept**, steps every 0.1 s or faster cost under 0.1 dB at 53 Hz/s and 0.5 to 0.6 dB at 160 Hz/s. One-second steps cost 12 to 34 dB.
- **If phase is random**, every interval shorter than the tone costs 3 to 23 dB (the largest is one-second steps at 160 Hz/s inside a 1.28 s tone) and, at small steps, faster stepping costs more: 9 dB at 20 ms for a 160 ms tone, 18 dB for a 1.28 s tone.
- **The cases pull in opposite directions.** Small, frequent steps are the remedy in (a) and the worst choice in (b).
- **Limits.** Column (b) is a detector that still sums coherently across the tone; a receiver that knew the step instants could add the pieces' energies, at a loss not computed. Amplitude is assumed constant, so a mute or transient is in neither column. This is signal loss for one tone, not a detection threshold.

The repository already treats an RF retune as a random-phase event in its hopping mode, and its guide says a PLL retune or an unbounded phase jump needs its own allowance `[documentation]` ([repository review][repo-3]). Only a bench measurement of this radio can say which column applies.

## What existing tracking programs send

| Program | Computes | Sends to the radio | Granularity |
|---|---|---|---|
| SatPC32 ([manual, 2006][satpc32-manual]; guides of [2020][ve4sw] and [2025][w4atc]) | Once per second; ×5 or ×10 selectable | When the higher band's Doppler has moved by the "Interval": 70 Hz for SSB/CW by default, 0 allowed | Not stated |
| Gpredict ([source, 2026][gpredict]) | Each cycle: 1000 ms by default, 10–30,000 ms settable | When the target differs by 1 Hz or more | 1 Hz |
| WSJT-X ([source][wsjtx-astro], [guide][wsjtx-vhf]) | Once per second | One mid-period frequency for radios that cannot retune while transmitting | Whole hertz |
| SkyRoof 1.60 ([guide, 2025][skyroof]) | Receive corrected in its own SDR | Commands every 100 ms by default | Not stated |

All `[documentation]` ([section 2][prac-2]). GNU Radio tools correct per sample with continuous phase and have no steps. In practice the radio link sets the rate: one FT-847 station needed about 2.5 s per duplex update, and 200 to 300 ms after Hamlib's delays were cut `[operator report, one station]`. None of these reports is for an IC-7100.

**Staircase sizes.** A correction held for T seconds is wrong by up to the rate times T `[derived]` ([section 5.1][prac-51]; [script output][prac-out]; overhead pass, non-rotating Earth; 145.9 / 435.6 MHz):

| Orbit | Peak rate | T = 1 s | T = 0.2 s | T = 0.1 s |
|---|---:|---:|---:|---:|
| 500 km | 52 / 156 Hz/s | 52 / 156 Hz | 10 / 31 Hz | 5.2 / 16 Hz |
| 800 km | 30 / 90 Hz/s | 30 / 90 Hz | 6.0 / 18 Hz | 3.0 / 9.0 Hz |
| 1500 km | 13 / 40 Hz/s | 13 / 40 Hz | 2.7 / 7.9 Hz | 1.3 / 4.0 Hz |

A 20° pass has 6–22 and 19–65 Hz/s. SatPC32's default gives 70 Hz steps on the higher band whatever the rate, about 23 Hz on the lower `[derived]`. The modem's reference tone spacing is 6.25 Hz.

**The one documented "safe step" rule.** WSJT-X's Echo-mode text asks for at least 20 Hz of tone spacing if the dial moves in 10 Hz steps: a step no larger than half the spacing `[review inference]` ([section 3.2][prac-32]). For the modem that is 3.1 Hz at 6.25 Hz spacing (derived here). The rule says nothing about phase.

**Operator evidence is thin.** One operator, on a second receiver, heard a CW tone change abruptly at a 10 Hz interval and found 0 smoothest `[operator report, one station]` ([post][bb-k2mo]). Six operators found 100 ms updates sufficient for FT4 (20.8 Hz tone spacing) with IC-9700 and FlexRadio equipment `[operator report]` ([article][ft4]). No controlled measurement of decoding against step size was found.

## Professional practice, and correcting in the audio

- **Keep phase continuous.** An Earth station sweeping its uplink keeps RF phase continuity at all times `[standard: CCSDS 401.0-B-32, recommendation 2.1.4A]` ([CCSDS][ccsds401]).
- **Freeze the correction inside a transmission.** A satellite NB-IoT or eMTC terminal shall not change its Doppler pre-compensation during a repetition period, only in defined gaps or at segment starts `[standard: 3GPP TS 36.102 v18.14.0, clauses 6.4A.1 and 6.4B.1]` ([ETSI][ts36102]).
- **Why.** Both avoid an unmodelled discontinuity inside something the receiver integrates over `[review inference]` ([section 5.4][prac-54]). WSJT-X's mid-period frequency is the amateur form.

Both reviews describe one arrangement that matches these norms: hold the radio still for a word, remove the predicted Doppler with a smooth, phase-continuous oscillator in the audio, and retune only between words. It is an option, not a chosen design ([note 90][n90]). Its arithmetic is how far the uncompensated Doppler moves in one word ([kinematics output][kin], Table 3, `[modelled]`; one-way, worst word position of the highest pass):

| Example | 5.12 s word | 12.8 s word |
|---|---:|---:|
| 500 km, 435.1 / 145.9 MHz | 814 / 273 Hz | 2028 / 680 Hz |
| RS-44-like, 435.1 / 145.9 MHz | 271 / 91 Hz | 678 / 227 Hz |

The [README][calc] carries the same figures; an earlier edition gave 503 Hz for the RS-44-like 12.8 s word, from a lower pass, and was corrected to the output's 678 Hz after this note's writer reported the mismatch. An SSB passband is about 2.2 to 2.8 kHz, the reference lattice occupies 450 to 2643.75 Hz and its guarded pool 1475 to 2268.75 Hz `[documentation]` ([repository review][repo]). At the worst moment of a 500 km pass at 435.1 MHz the longer word's movement is nearly the passband's width; on the RS-44-like example at 145.9 MHz it is a tenth. A tone the radio's filter has removed cannot be recovered by searching `[documentation]`.

**How often to evaluate the prediction** `[derived]` ([software review][sw-3]; 435.1 MHz, from a low pass at 1450 km to overhead at 400 km). Holding it for 0.1 s leaves 2 to 18 Hz and for 1 s 20 to 180 Hz. One evaluation per second with cubic interpolation stays under 0.01 Hz.

## Latency and the clock as timing error

| Contribution | What is known | Label |
|---|---|---|
| CI-V time on the wire | Frequency write and acknowledgement: 17 bytes, 8.9 ms at 19,200 baud, the radio's fastest. Select, write, select (without command 25): 43 bytes, 22 ms. At 4800 baud: 35 and 90 ms | `[derived]`, serial arithmetic only |
| CI-V execution | Not found measured. The instant a commanded frequency takes effect is uncertain by "at least several milliseconds and plausibly tens" | `[review inference]` |
| USB audio | Codec filter delay 0.3–0.4 ms. Windows shared-mode buffers 10 ms. PipeWire default 21 ms, range 0.7–171 ms. The radio's own processing delay is not given | `[documentation; derived]` |
| Audio and command path, total | Roughly 35 to 60 ms each way, more with large buffers; fixed for a configuration, but a half-duplex radio cannot loop back through itself to calibrate it | `[review inference]`, no measurement |
| Computer clock | Internet NTP: about 1 ms ([Novick and Lombardi 2015][novick-doi], abstract only, controlled networks); ±30 ms typical, ±100 ms worst ([GPSD][gpsd-howto]); 5 to 100 ms ([NTP FAQ][ntpfaq]). GPS sentences without pulse-per-second: about 1 s. Default stand-alone Windows corrects only past 1 s | `[documentation]` |

From sections [6][hw-6], [7][hw-7] and [8][hw-8] of the hardware review. The NTP sources disagree by two orders of magnitude, and a client cannot know its own accuracy `[documentation]` ([chrony FAQ][chrony-faq]). The modem takes UTC from the system clock; its error is declared by the operator, not measured, and the Audio error declaration defaults to 70 ms `[documentation]` ([repository review][repo-5]).

These times add before they are multiplied by the Doppler rate. At 435.1 MHz (derived here: δt × 53 and 159 Hz/s; the last two rows are Table 3 of the [kinematics output][kin], `[modelled]`):

| δt | What gives it | Offset, RS-44-like to 500 km overhead | Drift left |
|---:|---|---:|---:|
| 1 ms | LAN NTP | 0.05–0.16 Hz | — |
| 9–22 ms | CI-V wire time at 19,200 baud | 0.5–3.5 Hz | — |
| 30 ms | Internet NTP, typical per GPSD | 1.6–4.8 Hz | — |
| 35–60 ms | Uncalibrated audio and command path | 1.9–9.5 Hz | — |
| 0.1 s | Internet NTP, worst case | 5.3–15.9 Hz | 0.025–0.20 Hz/s |
| 1 s | Default Windows; GPS sentences; what SatPC32 asks of the clock | 53–159 Hz | 0.25–2.0 Hz/s |

At 145.9 MHz each is a third. The hardware review's own table uses 100 to 300 Hz/s and reads higher. The full timing budget, with orbit error and station position, is in [note 20][n20].

## A second receiver for any loop measurement

A loop measurement needs the downlink heard while transmitting: a second receiver, a helper or a full-duplex radio. No source describes a half-duplex station checking its own uplink frequency any other way ([section 7][prac-7]). What goes wrong ([section 10][hw-10]):

- **Overload.** [AA2TX's note][desense] describes the receiver or preamplifier being overloaded by the station's own transmitter: lost sensitivity, noise or intermodulation only while transmitting, with 2 m transmit and 70 cm receive the common case `[operator report]`. It gives no levels.
- **The AMSAT index against the note.** [AMSAT's index page][amsat-hints] (15 February 2026) attributes the overload to the third harmonic `[documentation]`; the note describes overload.
- **Where the harmonic falls** `[derived]`. For RS-44 it is 437.805–437.985 MHz, 2.1 MHz above the 435.610–435.670 MHz downlink; for FO-29, 437.700–438.000 MHz, 1.8 MHz above 435.800–435.900 MHz. That is outside the wanted channel and inside any 70 cm preamplifier and a wideband dongle's tuner.
- **Levels are assumed.** At the ARRL's 67 dB worst-case spurious figure (not a harmonic measurement) it would be −20 dBm at 50 W and −36 dBm at 1.4 W `[derived]`.
- **Documented remedy** `[operator report]`. A 2 m/70 cm diplexer with at least 60 dB between ports, or 10 to 20 feet between antennas. Sixty decibels leaves the fundamental at −29 dBm from 1.4 W `[derived]`. No before-and-after measurement is given.
- **A second reference.** A dongle is ±436 Hz per ppm at 435.6 MHz, with an initial offset of 0 to 2 ppm (RTL-SDR Blog V3) or about 1.5 ppm typical (FUNcube Dongle Pro+) by the makers' figures `[documentation]`. The loop then mixes two references.

No write-up of a dongle beside an IC-7100 was opened, and neither dongle's overload level was found.

## Antennas, feedline, preamplifier and low power

One omnidirectional design was read in full, a parasitic Lindenblad for 70 cm ([AA2TX, 2006][lindy]); eggbeater, turnstile, quadrifilar and vertical antennas were not sourced ([section 11][hw-11]).

- **Pattern.** Right-hand circular, mostly below 30° elevation, 7.47 dBic at 3° when 10 feet above real ground `[modelled: EZNEC]`. That figure includes ground reflection.
- **Feedline.** About 100 feet of coax lost 2.2 dB at 436 MHz `[measured: one installation]`.
- **Receive noise figure.** Loss ahead of the radio adds directly: 6.2 to 7.2 dB with that feedline and the internal preamplifier, 15 to 18 dB without `[derived]`. The review's mast-head preamplifier example is an assumption.
- **Sequencing.** The radio has one connector for 144 and 430 MHz, a per-band transmit delay of 10 to 30 ms, a send output and a push-to-talk lock `[documentation]`. With a diplexer, a 70 cm preamplifier sits in a leg that never carries the 2 m transmission `[review inference]`.

**Below the minimum power** ([section 12][hw-12]). The power control reaches 1.4 W at 144 MHz and 0.9 W at 432 MHz `[measured: ARRL, one unit]`; the manual says 2 W. Less audio drive gives 140, 14 and 1.4 mW at −10, −20 and −30 dB `[derived]`, but the radio's residuals stay: 30 dB down, the signal is only about 25 dB above the residual carrier `[derived; suppression measured at HF]`. An attenuator in the 2 m leg of a diplexer lowers both and leaves reception alone `[review inference]`. No operator description of an attenuated uplink was opened. What power the link needs is in [note 50][n50].

## Full-duplex radios, for context

The IC-9700 is full duplex with a satellite mode, 0.5 to 100 W on 144 MHz, and a 10 MHz input that corrects its oscillator periodically without phase-locking it `[documentation]`. The IC-9100, IC-910H and FT-847 also have satellite memories, by third-party transcriptions. Paired radios and SDR transceivers were not researched ([section 13][hw-13]).

## What this note does not establish

- **Step behaviour.** Phase, muting, transmitted transient and command-to-effect time at a step, for this or any Icom radio.
- **Transmit-time retuning.** Anything beyond two posts and a code path; whether a write to the unselected VFO is accepted while keyed; which firmware added commands 25 and 26.
- **Cross-band split.** Whether the manual states it, its turnaround, and what the audio does at a VFO exchange.
- **Latency** of receive processing, transmit modulator, USB audio and CI-V execution.
- **Passband in data mode.** Whether the transmit bandwidth setting applies in data mode, which is how the modem would drive the radio, and the properties of the 12 kHz IF output.
- **This radio's reference.** Accuracy as delivered and key-down, warm-up and fan behaviour at 145 and 435 MHz, beyond one on-file warm-up figure; the REF Adjust step; the codec crystal's tolerance.
- **Operator practice.** Nothing first-hand and detailed on an IC-7100 with a linear transponder. The stepping evidence is one operator's CW observation and FT4 practice on other radios.
- **Second receiver, antennas, power.** Dongle overload levels, measured isolation, the real harmonic level; any omni but one Lindenblad; preamplifier and attenuator practice.
- **Clock.** Measured NTP accuracy on consumer links.
- **How the sources were read.** The full manual came through a third-party transcription with scrambled tables, and its CI-V table was not confirmed against Icom's own. Hamlib, flrig and Gpredict were read through a summarising tool; the last 88,000 characters of Hamlib's `icom.c` were not read. The DDS word lengths are recalled values.
- **Not opened.** The hardware review's searching stopped after eleven searches. Unread: Icom's own full manual and firmware notes; the AD9951 and AD9837 datasheets; the [2014 AMSAT-BB thread][bb-2014] on the IC-7100 with SatPC32 and the thread on changing transmit frequency while transmitting (both refused); a report of Hamlib forcing VFO B on an IC-7100; the RSGB RadCom review and the Sherwood table; Mills's NTP papers; SatPC32's command resolution; CCSDS 413.0-G.
- **This note opened no source.** It re-ran only the kinematics program, whose output matched the saved file.

## Open questions

Bench measurements of the actual radio would settle the first four.

1. **Step behaviour.** Across a CI-V step of 1 to 100 Hz at 145.9 and 435 MHz, in receive and transmit: is RF phase kept, is there a mute or amplitude transient, and do the two DDS updates show separately?
2. **Transmit-time retuning.** Does this radio and firmware accept command 05, and command 25 to the unselected VFO, while keyed, and what does the transmitted signal do?
3. **Latency.** Time from a CI-V command to the frequency change; audio in to RF out and RF in to audio out for each audio configuration; repeatability between sessions; cross-band turnaround.
4. **Key-down drift.** The frequency trace at minimum power over one word and over a pass, on both bands, and the reference offset as delivered.
5. Does split hold the two VFOs on different bands? The hardware review calls this a one-minute check.
6. What level reaches a second receiver at 1.4 W and below, with and without a diplexer?
7. What is the station computer's actual clock error, and can the bound its operating system reports be trusted?
8. If steps do not keep phase, what does a receiver that knows the step instants lose ([note 65][n65])?

[hw]: reviews/review-ic7100-and-station-hardware.md
[hw-1]: reviews/review-ic7100-and-station-hardware.md#1-the-radio-as-documented-and-as-measured
[hw-2]: reviews/review-ic7100-and-station-hardware.md#2-how-the-frequency-is-made
[hw-3]: reviews/review-ic7100-and-station-hardware.md#3-frequency-accuracy-and-drift-at-145-and-435-mhz
[hw-4]: reviews/review-ic7100-and-station-hardware.md#4-satellite-operation-with-one-ic-7100
[hw-5]: reviews/review-ic7100-and-station-hardware.md#5-turnaround-steps-and-the-stations-own-echo
[hw-6]: reviews/review-ic7100-and-station-hardware.md#6-audio-path-and-sample-clocks
[hw-7]: reviews/review-ic7100-and-station-hardware.md#7-command-timing-and-stepped-tuning
[hw-8]: reviews/review-ic7100-and-station-hardware.md#8-station-clock
[hw-10]: reviews/review-ic7100-and-station-hardware.md#10-hearing-the-downlink-while-transmitting-a-second-receiver
[hw-11]: reviews/review-ic7100-and-station-hardware.md#11-antennas-feedline-and-preamplifiers
[hw-12]: reviews/review-ic7100-and-station-hardware.md#12-getting-below-the-minimum-power
[hw-13]: reviews/review-ic7100-and-station-hardware.md#13-full-duplex-and-other-radios-for-context
[hw-out]: reviews/scripts/review-ic7100-and-station-hardware-numbers.out.txt
[prac]: reviews/review-doppler-compensation-practice.md
[prac-2]: reviews/review-doppler-compensation-practice.md#2-amateur-tracking-software
[prac-32]: reviews/review-doppler-compensation-practice.md#32-update-interval-resolution-and-the-transmit-rule
[prac-51]: reviews/review-doppler-compensation-practice.md#51-step-size-from-update-rate
[prac-53]: reviews/review-doppler-compensation-practice.md#53-what-happens-inside-the-radio
[prac-54]: reviews/review-doppler-compensation-practice.md#54-professional-norms-on-stepping
[prac-7]: reviews/review-doppler-compensation-practice.md#7-half-duplex-and-blind-uplink-operation
[prac-out]: reviews/scripts/review-doppler-compensation-practice-residuals.out.txt
[sw-3]: reviews/review-software-and-data-sources.md#sizes-of-the-error-from-each-shortcut
[sw-11]: reviews/review-software-and-data-sources.md#11-radio-control-options
[repo]: reviews/review-matrix-modem-repository-context.md
[repo-3]: reviews/review-matrix-modem-repository-context.md#3-drift-curvature-and-slew
[repo-5]: reviews/review-matrix-modem-repository-context.md#5-timing
[repo-gaps]: reviews/review-matrix-modem-repository-context.md#gaps-and-ambiguities-found
[tone]: calc/tone_loss_under_residual_doppler.out.txt
[kin]: calc/doppler_pass_kinematics.out.txt
[calc]: calc/README.md
[osc]: ../../oscillator/Fable-5.2/31-tcxo-transceivers.md
[n10]: 10-doppler-over-a-pass.md
[n20]: 20-orbit-prediction-and-timing-error.md
[n30]: 30-satellites-and-transponders.md
[n50]: 50-link-budget-coexistence-and-rules.md
[n65]: 65-receiving-under-residual-doppler.md
[n90]: 90-possible-implementations.md
[qst]: https://www.randl.com/rev/icom/ic7100.pdf
[ab4oj]: https://www.qsl.net/ab4oj/icom/ic7100/7100notes.pdf
[basic]: https://icomuk.co.uk/files/icom/PDF/productManual/IC-7100_ENG_Paper_0.pdf?pdf=IC-7100-Manual
[sm]: https://ok2haz.ok2kld.cz/ok2haz/wp-content/uploads/2017/01/IC-7100_service_manual.pdf
[pcm2901]: https://www.ti.com/lit/ds/symlink/pcm2901.pdf
[amsat-linear]: https://www.amsat.org/linear-satellite-frequency-summary/
[amsat-hints]: https://www.amsat.org/station-and-operating-hints/
[desense]: https://www.amsat.org/a-simple-desense-filter-for-mode-j-satellites/
[lindy]: http://www.amsat.org/wordpress/wp-content/uploads/2014/01/70ParaLindy.pdf
[hamlib-7100]: https://raw.githubusercontent.com/Hamlib/Hamlib/master/rigs/icom/ic7100.c
[hamlib-icom]: https://raw.githubusercontent.com/Hamlib/Hamlib/master/rigs/icom/icom.c
[wfview]: https://gitlab.com/eliggett/wfview/-/raw/master/rigs/IC-7100.rig
[flrig]: https://raw.githubusercontent.com/w1hkj/flrig/master/src/rigs/icom/IC7100.cxx
[gpredict]: https://raw.githubusercontent.com/csete/gpredict/master/src/gtk-rig-ctrl.c
[bb-2019-11]: https://mail.amsat.org/archives/pipermail/amsat-bb/2019-November/075466.html
[bb-2019-09]: https://mail.amsat.org/archives/pipermail/amsat-bb/2019-September/074755.html
[bb-k2mo]: https://mail.amsat.org/archives/pipermail/amsat-bb/2020-November/080284.html
[bb-2014]: https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/thread/B55BDP4I5GBE4CF226YW7PIE5BKGZYXO
[satpc32-manual]: http://www.dk1tb.de/manual_e.pdf
[ve4sw]: https://www.amsat.org/wordpress/wp-content/uploads/2020/01/SatPC32-IC9700-Setup-1.pdf
[w4atc]: https://w4atc.ncsu.edu/wp-content/uploads/2025/01/SatPC32_Setup_W4ATC_V3.pdf
[wsjtx-astro]: https://raw.githubusercontent.com/WSJTX/wsjtx/master/widgets/astro.cpp
[wsjtx-vhf]: https://raw.githubusercontent.com/WSJTX/wsjtx/master/doc/user_guide/en/vhf-features.adoc
[skyroof]: https://ve3nea.github.io/SkyRoof/users_guide/skyroof_users_guide.pdf
[ft4]: https://edge.flexradio.com/www/uploads/20200818232601/The-AMSAT-Journal-May-June-2020-FT4.pdf
[ccsds401]: https://ccsds.org/Pubs/401x0b32.pdf
[ts36102]: https://www.etsi.org/deliver/etsi_ts/136100_136199/136102/18.14.00_60/ts_136102v181400p.pdf
[novick-doi]: https://doi.org/10.1109/FCS.2015.7138909
[gpsd-howto]: https://gpsd.gitlab.io/gpsd/gpsd-time-service-howto.html
[ntpfaq]: https://www.ntp.org/ntpfaq/ntp-s-algo/
[chrony-faq]: https://chrony-project.org/faq.html

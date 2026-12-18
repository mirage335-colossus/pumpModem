# Doppler over a pass: shift, rate and what two hops do

17 December 2026 · derived and theoretical kinematics, with a few published and measured figures · research only: no modem code changed. Sources: [the kinematics review][kin] (R) and its [script output][kin-out]; the theoretical [pass][calc-out] and [tone-loss][tone-out] calculations (C; [README][calc-readme]); the [repository-context][repo] and [compensation-practice][practice] reviews.

One hop to a low satellite shifts a carrier by ±20 to ±24 ppm: ±2.9 to ±3.5 kHz at 145.9 MHz and ±8.6 to ±10.4 kHz at 435.1 MHz for orbits of 400 to 1450 km. The shift is largest at the horizon. The rate is largest at closest approach, 43 to 185 Hz/s at 435.1 MHz overhead and about a third of that on a 10° pass. A station's own loop through an inverting transponder sees the shift of the difference frequency. A link between separated stations cancels less, and the time scale is stretched by the sum of both hops in every case. Nearly every figure is computed from geometry; none was measured on a low-orbit amateur transponder.

## How to read the figures

- **R** figures are `[derived]` by the review's script unless labelled otherwise: circular orbit, spherical Earth, no Earth rotation except in its section 2, 145.9 and 435 MHz.
- **C** figures are `[modelled]` and theoretical: two-body orbits, a rotating spherical Earth, an observer at 40° N, 145.9 and 435.1 MHz, no atmosphere, relativity or light time. A headline value is the larger of a seven-day ensemble of passes and a constructed overhead pass. "-like" marks an orbit's resemblance, not a satellite's elements.
- β is range rate over the speed of light, positive when receding. TCA is the time of closest approach. 435 and 435.1 MHz differ by 0.02 %.
- *Loop*: a station's own signal returned. *Link*: station A up, station B down. *Timing error* δt: how early or late a predicted curve is, whatever the cause.
- Modem terms are `[documentation]` ([repository-context review][repo-wave]): tones of 16 to 160 ms on spacings of 62.5 to 6.25 Hz; a ten-bit word of 5.12 s, 10.24 s with two copies, 12.8 s with in-band hop.
- `[derived here]` is this note's arithmetic.

## What moves and how much

Largest one-way values over a pass, written as 145.9/435 MHz; the second derivative is at 435 MHz.

| Orbit | Shift ±kHz: R | C | Rate Hz/s: R | C | Second derivative Hz/s²: R | C |
|---|---|---|---|---|---|---|
| 400 km (C: 51.6°) | 3.51/10.48 | 3.38/10.07 | 67/201 | 62/185 | 3.21 | 2.85 |
| 500 km (C: 97.4°) | 3.44/10.25 | 3.47/10.36 | 52/156 | 53/159 | 1.97 | 2.03 |
| 800 km (C: 98.6°) | 3.22/9.61 | 3.27/9.74 | 30/90 | 31/92 | 0.68 | 0.70 |
| 1200 km (R); RS-44-like, 1175 × 1510 km, perigee (C) | 2.97/8.86 | 3.00/8.94 | 18/54 | 19/56 | 0.26 | 0.28 |
| 1500 km (R); AO-7-like, 1450 km (C) | 2.80/8.36 | 2.89/8.60 | 13/40 | 14/43 | 0.15 | 0.17 |

R: [sections 3][k3] and [4][k4]. C: [README][calc-readme]; [output][calc-out] Tables 2 and 2b.

- **Shift** peaks at the horizon at (v/c)(R/r): 24.1, 22.1 and 19.2 ppm at 400, 800 and 1500 km. A pass peaking at 10° still reaches 15.6 ppm at 800 km (R).
- **Rate** peaks at closest approach, at Rv²/(rhc) overhead (R, [section 1][k1]). For passes peaking at 10°, 30°, 60° and 90°, R gives 45, 85, 137 and 156 Hz/s at 500 km and 29, 51, 79 and 90 Hz/s at 800 km (435 MHz); a 10° pass has 29 to 35 % of the overhead rate. C's 10–20° class has about 40 % (Table 1). That class is set by its upper edge, where R gives 41 to 46 %.
- **The rate's own rate of change** peaks ±27, ±34, ±57 and ±117 s from closest approach for 400, 500, 800 and 1500 km overhead, and scales as 1/h². The third derivative, 0.209 Hz/s³ at 400 km and 0.021 at 800 km at 435 MHz, scales as 1/h³.
- **Inclination** acts through Earth rotation: the angular rate seen from the moving ground is about w_s − w_E·cos i. R's rotating simulation finds −8 % in overhead rate for prograde orbits near 52° and +2 to +4 % for retrograde sun-synchronous-type orbits ([section 2][k2]). C finds 127.7 against an unrotated 138.5 m/s² at 400 km and 51.6°, the whole gap between 201 and 185 Hz/s. R's simulation and C agree within 0.2 % at 500, 800 and 1450 km `[derived here]`.
- **Asymmetry.** Rotation makes the two halves of the curve unequal about closest approach by 0.05 to 0.34 ppm, 22 to 150 Hz at 435 MHz (R).

Other bands and orbits, one-way:

- **29.45 MHz:** ±0.65 kHz and 6.1 Hz/s at 800 km (R); ±0.58 to ±0.70 kHz and 2.9 to 12 Hz/s for 1450 to 400 km (C).
- **1268 MHz:** ±28.0 kHz and 261 Hz/s at 800 km (R); ±25 to ±30 kHz and 126 to 521 Hz/s (C).
- **2400 MHz:** ±53.0 kHz and 494 Hz/s at 800 km (R); ±47 to ±57 kHz and 238 to 986 Hz/s (C).
- **5800 km:** ±4.2 to ±4.35 kHz at 435 MHz and about 4 Hz/s (R, inclination assumed); ±4.16 kHz and 3.9 Hz/s (C).
- **QO-100, geostationary, as measured:** about 5 ppb peak to peak on its beacons, 52 Hz at 10.49 GHz, over a sidereal day; the downlink sat 144 Hz high from a drifting translation oscillator `[measured, one station]` ([Estévez 2019][estevez-2019]; [2018][estevez-2018]). A user path at 2.5 ppb per hop would see about ±32 Hz, slewing at most 2.4 mHz/s (R).

## Published closed forms and tables

- **Ali, Al-Dhahir and Hershey (1998)** ([paper][ali]) assume a circular orbit, a spherical Earth and a great-circle track at constant Earth-fixed angular rate. Given the true maximum elevation and TCA, the form misses R's rotating simulation by up to 0.16 to 0.74 ppm across six low-orbit cases (the review's 0.2 to 0.7), 68 to 324 Hz at 435 MHz, and by 1.21 ppm at 5800 km. The error is largest on low passes ([section 2][k2]). R saw only the abstract and a transcript without equations, and took the formula from [Tanash et al. 2025][tanash]. It reads the form as good for sizing a search and too coarse to steer tones a few hertz apart `[review inference]`.
- **3GPP TR 38.811** ([2 GHz table][tr38811]) `[standard]` gives ±48 kHz and 544 Hz/s at 600 km, ±40 kHz and 180 Hz/s at 1500 km, ±15 kHz and 6 Hz/s at 10,000 km. R's formula gives 46.1 and 581, 38.4 and 182, 12.8 and 6.3: the shifts are 4, 4 and 17 % high and the 600 km rate 6 % low, unexplained.
- **3GPP TR 38.821**'s 24 ppm and 0.27 ppm/s at 600 km are `[second-hand]`; one preprint prints 24 and 0.93 ppm under swapped headings ([Liberg et al.][liberg]).
- **VK3JED** `[operator report]` ([page][vk3jed]) gives ±3.27 and ±9.76 kHz for 800 km, 1.4 to 1.6 % above the unrotated formula; C's retrograde 800 km example gives ±3.27 and ±9.74 kHz.
- **WA4SCA** `[operator report]` ([2010][biddle]) is within 8 % at 800 and 1500 km. Its 8000 km row is 1.85 times the horizon value; R would not use it.

## Two hops through a transponder

Station A transmits f_u; station B receives near the nominal downlink f_d. β_A and β_B are the uplink and downlink range rates over c, and δf_LO is the translation oscillator's error. To first order (R, [section 6][k6]):

    non-inverting (f_d = f_u + f_T):   f_rx = f_d − (f_u·β_A + f_d·β_B) ± δf_LO
    inverting     (f_d = f_LO − f_u):  f_rx = f_d + (f_u·β_A − f_d·β_B) + δf_LO

- **Loop** (β_A = β_B). An inverting transponder returns the shift of a carrier at f_d − f_u, 289.2 MHz for 145.9 and 435.1 MHz in either direction. A non-inverting one returns the sum, 175.4 MHz for 145.9 MHz up and 29.45 MHz down (C).
- **Link.** Each hop has its own range rate. Through an inverting transponder the net shift lies within ±(f_u + f_d)·β_max, approached with the satellite between two distant stations. In R's circular, non-rotating model both hop rates are negative throughout a pass; they add when non-inverting and subtract when inverting, leaving at most max(f_u, f_d) times the one-way rate when one station is at closest approach and the other far from it (R). A distant station's signal can therefore slew faster than one's own loop.

| Band pair, orbit (overhead pass) | Loop ±kHz; Hz/s: R | C | Link bound: R |
|---|---|---|---|
| 145.9 and 435 MHz inverting, 500 km | 6.81; 104 | 6.88; 106 | 13.68; 156 |
| Same, 800 km | 6.39; 59.5 | 6.47; 61.0 | 12.83; 89.6 |
| Same, 1200 km (R); RS-44-like (C) | 5.89; 35.6 | 5.93; 35.2 | 11.83; 53.6 |
| AO-7 Mode B, 432.15 up, 145.95 down, inverting, 1450 km | about 5.6; 27 | 5.72; 28.6 | 11.3; 41 |
| AO-7 Mode A, 145.9 up, 29.45 down, non-inverting, 1450 km | 3.40; 16.7 | 3.47; 17.4 | 3.40; 16.7 |

C is its co-located ensemble value at 145.9/435.1 MHz (Table 2). For QO-100 R gives about ±0.03 kHz and 0.002 Hz/s.

R's link example is two stations on one ground track, both with overhead passes at 800 km, 145.9 MHz up and 435 MHz down, inverting ([script output][kin-out], section F2):

| B ahead of A | Net shift, Hz | Largest net rate | Net zero after A's TCA (B's TCA) |
|---|---|---|---|
| 500 km | −6220 to +6411 | 73.3 Hz/s | 102 s (76 s) |
| 2000 km | −2624 to +11,095 | 88.5 Hz/s | 340 s (302 s) |
| 3000 km | +8625 to +12,188 | 53.8 Hz/s | none (453 s) |

The net zero is at neither station's closest approach. It lies outside the interval between them, on the side of the station using the higher band: after both here, and 26 to 38 s before A's with the bands exchanged. For a non-inverting transponder it falls between the two (R). An inverting transponder also mirrors the audio spectrum `[review inference]`.

**Constant at the satellite.** Williamson's rule ([1994, updated 1999][williamson]) `[documentation]` has every station tune both transmitter and receiver so that its signal stays at one frequency at the satellite; he calls it practical only under computer control. It implies `[review inference]` that each station needs only its own range rate and corrects only its own hop: A removes f_u·β_A, B removes f_d·β_B, and both Doppler terms above vanish at any separation. What is left is δf_LO, common to every signal, and each radio's reference: ±0.5 ppm is up to ±290 Hz for two radios through such a transponder (R, [section 9][k9]).

The rule works only if every station in a contact follows it ([practice review][practice-conv]). About half did in one 2010 survey `[operator report, one listener]` ([Biddle][biddle]), and two ARRL publications reportedly give opposite advice `[operator report]` ([post][krogstad]). What a station that ignores the rule does to others is for notes [60][n60] and [70][n70].

## Time scale and delay

- **Compression.** The waveform arrives on a time axis scaled by (1 − β) per hop, so carrier, lattice and tone clock scale together: at most 24.1, 22.1 and 19.2 µs/s at 400, 800 and 1500 km (R, [section 5][k5]), and ±19.8 to ±23.8 ppm for C's low orbits.
- **Two hops add.** A frequency translation leaves the time axis alone, so the factors add as β_A + β_B for both transponder types: about 44 ppm for co-located stations at the horizon (R) and ±39.6 to ±47.6 ppm in C, even where an inverting transponder cancels part of the carrier shift.
- **Delay.** One way it runs from 1.33 ms overhead to 7.65 ms at the horizon at 400 km, and 5.00 to 15.42 ms at 1500 km; the swing over half a pass is 6.3 to 10.4 ms (R). C gives 1.4 to 15 ms. Two hops add.
- **Is a pure frequency shift enough?** (R.) With the carrier shift removed, a tone at audio frequency f_a is still off by f_a·β: at most 0.066 Hz at 3 kHz on one hop and 0.13 Hz on two, 1 to 2 % of a 6.25 Hz spacing. The timing slip per hop is 3.5 µs in a 160 ms tone and 290 µs in 13 s. The product β·B·T reaches 0.1 after 1.5 s for a 3 kHz band, 72 s for 62.5 Hz and about 12 minutes for 6.25 Hz. R reads this as adequate for per-tone energy detection over one word and marginal for long coherent windows or very long holds `[review inference]`.
- The repository's static sample-clock allowance is ±100 ppm `[documentation]` ([repository-context review][repo]). No source says whether it may absorb a path term that reverses during a pass.

## Small terms

From R, [sections 7][k7] and [8][k8]. C omits them all.

- **Relativity.** An orbiting oscillator is offset by −0.124 to −0.065 Hz at 435 MHz for 400 to 1500 km, after [Larson et al. 2007][larson] and [Ashby 2003][ashby] `[modelled]`. It is constant and cannot be told from oscillator error.
- **Second order.** β², and the two-hop product β_A·β_B, are 0.16 to 0.25 Hz at 435 MHz at the horizon and zero at closest approach.
- **Light time.** Using reception instead of emission time is worth 0.24 Hz at 435 MHz on an 800 km overhead pass. C's README puts its omission at about 0.3 Hz.
- These three are smooth, predictable and negligible against a 6.25 Hz spacing `[review inference]`.
- **Ionosphere.** The added shift is +1.345 × 10⁻⁷·(dN_T/dt)/f, from [ITU-R P.531-14][p531] `[standard]`: 45.6, 9.21, 3.09, 1.06 and 0.56 Hz per TECU/s at 29.45, 145.9, 435, 1268 and 2400 MHz. It goes as 1/f, opposite to geometry, and flattens the curve. Largest shift for one hop on an 800 km overhead pass:

| Case | 145.9 MHz | 435 MHz | 29.45 MHz |
|---|---|---|---|
| Moderate, 10 TECU vertical | 0.67 Hz | 0.22 Hz | 3.3 Hz |
| Severe, 30 TECU | 2.0 Hz | 0.67 Hz | 10 Hz |
| Worst case, 100 TECU | 6.7 Hz | 2.2 Hz | 33 Hz |
| Travelling disturbance, 3 TECU over 750 km | 0.76 Hz | 0.25 Hz | 3.7 Hz |
| Gradient, 10 to 50 TECU per 100 km (assumed) | 3.0 to 15 Hz | 1.0 to 5.0 Hz | 15 to 74 Hz |

  The rate at 145.9 MHz is 0.007, 0.022 and 0.072 Hz/s for the first three rows, which put all the content below the satellite and overstate 400 to 600 km orbits. The disturbance row is scaled from a structure `[measured, two passes, one night]` ([Ohta et al. 1998][ohta]); the gradients are the reviewer's inputs. No measured ionospheric Doppler at these frequencies on a low-orbit pass was found. [Note 40][n40] treats the ionosphere as a channel.
- **Troposphere.** It is the same fraction at every frequency and steepens the curve: 0.71, 0.38, 0.15 and 0.06 Hz at 435 MHz at 2°, 5°, 10° and 20°, from an assumed mapping function. It is consistent with one Transit pass `[measured, one pass, read from a figure]` ([Hopfield 1972][hopfield]).

## What an uncompensated word sees

C, [output][calc-out] Table 3: one-way at 435.1 MHz, worst position in the pass, with departures from the least-squares line and parabola across the word. At 145.9 MHz every figure is a third (273 Hz across the 5.12 s word on the first pass).

| Pass | 160 ms tone moves | 5.12 s word: moves; off line; off parabola (Hz) | 12.8 s word (Hz) |
|---|---|---|---|
| 500 km, 88° | 25.5 Hz | 814; 4.3; 0.11 | 2028; 27; 1.75 |
| 500 km, 12° | 8.1 Hz | 260; 0.45; 0.004 | 651; 2.9; 0.06 |
| RS-44-like, 87° | 8.5 Hz | 271; 0.53; 0.005 | 678; 3.4; 0.08 |
| RS-44-like, 12° | 3.2 Hz | 104; 0.09; under 0.001 | 259; 0.55; 0.005 |

- **Reach** `[documentation]` ([repository-context review][repo-reach]): ordinary search ±31.25 Hz, guarded coded MFSK ±593.75 Hz, the 8 kHz wide-offset profile ±1,650 Hz, the wide receive IF ±3,500 Hz, the 32 kHz EME front end ±9,500 Hz. The one-way shift at 145.9 MHz spans the wide receive IF's reach; at 435.1 MHz it exceeds every geometry except, for the higher orbits, the last.
- **Drift budget** `[documentation]` ([section 3][repo-drift]): 0.58 Hz/s at 144 MHz and 1.8 Hz/s at 450 MHz for an IC-7100 pair in Auto. The only rate of tens of Hz/s exercised is a 70 Hz/s ramp in one synthetic EME replay. Uncompensated overhead rates are 25 to 100 times that budget `[derived here: 14–62 ÷ 0.58; 43–185 ÷ 1.8]`.
- **Inside one tone** little is lost ([tone-loss output][tone-out]). A drift sweeping β = r·T² bins costs 0.24 dB at β = 1 and 4.0 dB at β = 4. At 160 Hz/s a 64 ms tone loses 0.10 dB and a 160 ms tone 4.2 dB; at 53 Hz/s a 160 ms tone loses 0.44 dB.
- **Across a word** the lattice moves bodily: 814 Hz in 5.12 s is 130 spacings of 6.25 Hz or 13 of 62.5 Hz `[derived here]`.
- **Curvature.** R gives the departure from a constant-drift model as ½·f″·t²: 25 Hz after 5 s and 166 Hz after 13 s at 500 km ([section 4][k4]). C's 4.3 and 27 Hz are about six times smaller because C fits the best line across the word, where R extends a line from its start.

## What a timing error leaves behind

Inside one word the residual is close to an offset of (rate × δt) plus a drift of (second derivative × δt). C, Table 3, 435.1 MHz; the tabulated values run close to linearly from 0.02 to 10 s (1586 Hz and 20 Hz/s at 10 s on the first pass), and are a third at 145.9 MHz:

| δt | 500 km, 88° pass | RS-44-like, 87° pass | 500 km, 12° pass |
|---|---|---|---|
| 0.1 s | 15.9 Hz; 0.20 Hz/s | 5.3 Hz; 0.025 Hz/s | 5.1 Hz; 0.021 Hz/s |
| 1 s | 159 Hz; 2.0 Hz/s | 53 Hz; 0.25 Hz/s | 50.8 Hz; 0.21 Hz/s |

- **The README's RS-44-like figures were corrected after this note was drafted.** An earlier edition gave 3.9 Hz and 0.015 Hz/s at 0.1 s, and a 12.8 s word moving 503 Hz, for a lower pass of 39 Hz/s. The stored output has the ensemble's highest pass at 53 Hz/s, and re-running the program for this note reproduced it exactly. The README now carries the output's figures, and the tables here follow the output.
- **R agrees on scale** ([section 9][k9]): each 0.1 s costs up to 16 Hz at 500 km and 9 Hz at 800 km at 435 MHz, for about a minute around closest approach. Staying under 1 Hz there needs 6 ms and 11 ms.
- **Against a tone.** A static error of a quarter bin costs 0.9 dB and half a bin 3.9 dB (tone-loss Table 1). A quarter bin is 1.6 Hz for a 160 ms tone and 15.6 Hz for 16 ms `[derived here]`. The ordinary ±31.25 Hz reach corresponds to δt of 0.2 s on the 500 km pass and 0.6 s on the RS-44-like pass `[derived here: 31.25 ÷ 159; ÷ 53]`.
- **Residual drift does not show inside a tone.** At 2 Hz/s tones up to 0.32 s lose 0.01 dB or less (tone-loss Table 3). Across a 12.8 s word 2.0 Hz/s is 26 Hz `[derived here]`.
- **After a per-word fit** (500 km, 88°, δt = 1 s): fitting an offset alone leaves 5.2 Hz in a 5.12 s word and 12.9 Hz in 12.8 s; fitting offset and drift leaves 0.22 and 1.4 Hz.

How large δt is in practice is for [note 20][n20].

## Sensitivity of a predicted curve to unit errors

Largest change of the one-way curve, in hertz at 435 MHz. R ([section 9][k9]): passes peaking at 15°/30°/60°/90°. C ([output][calc-out] Table 4): passes near 12°/30°/88°.

| Unit error | R, 500 km | C, 500 km | R, 800 km | C, 800 km | C, RS-44-like |
|---|---|---|---|---|---|
| 1 s of timing | 54/85/137/156 | 51/83/159 | 34/51/79/90 | 31/51/92 | 20/25/53 |
| 1 km cross-track (R); station 1 km east (C) | 2.9/4.0/3.6/0 | 4.4/4.7/4.9 | 2.0/2.5/2.2/0 | 2.0/3.1/3.4 | 1.8/1.6/0.9 |
| Station 1 km north (C) | — | 6.7/11.8/21.8 | — | 4.9/7.8/13.3 | 3.4/4.3/8.6 |
| 1 km in height | 0.6/2.0/5.6/7.4 | 2.7/4.1/9.8 | 0.3/1.1/3.2/4.2 | 2.2/3.2/6.3 | 1.9/2.2/4.3 |
| Node moved 1 km (C) | — | 3.3/3.6/3.7 | — | 1.5/2.4/2.6 | 1.4/1.3/0.7 |

- Timing dominates, and R and C agree within the Earth-rotation term. One second is about 7.5 km along the orbit; 1 km of station position along the track is 0.13 s (R).
- Height differs by definition: R moves the satellite 1 km at an unchanged angular rate, and C raises the whole orbit, which changes its speed through the pass.
- C's station and node errors are geographic. On these near-polar orbits north is nearly along-track and east nearly cross-track, so they do not vanish overhead as R's pure cross-track error does.
- A semi-major-axis error accumulates: 100 m at 800 km is 1.8 s per day, about 160 Hz per day at 435 MHz overhead (R).

## Low-perigee elliptical examples (hypothetical)

No amateur linear transponder flies in such an orbit. C includes two as an upper bound on dynamics ([README][calc-readme]; Tables 2b and 3). With perigee overhead at 40° N, for 300 × 2000 km and then 250 × 6000 km, at 435.1 MHz (145.9 MHz in brackets):

- range rate 25.3 and 27.8 ppm; shift ±11.02 and ±12.10 kHz (±3.70 and ±4.06 kHz);
- rate 293 and 421 Hz/s (98 and 141 Hz/s); second derivative 6.5 and 12.3 Hz/s²;
- a 12.8 s word moves 3.70 and 5.27 kHz, 87 and 163 Hz off a line, 9.7 and 24 Hz off a parabola;
- δt = 0.1 s leaves 29 Hz with 0.65 Hz/s, and 42 Hz with 1.2 Hz/s.

That is 1.8 and 2.6 times the rate, and 3.2 and 6.1 times the second derivative, of a 500 km circular orbit. Away from perigee the orbits are gentler: the 40° N ensembles peak at 164 and 130 Hz/s. R's nearest case, an assumed 1000 × 58,800 km orbit, is bounded at 28 to 29 ppm near perigee ([section 3][k3]).

## What this note does not establish

- **Nothing was measured on a low-orbit amateur transponder.** Every low-orbit figure is geometry on a spherical Earth with two-body motion. The effects of drag, oblateness and eccentricity on asymmetry were not computed.
- **R's search stopped early**, after 14 searches, so an absence is not evidence that no source exists ([its list][k-limits]).
- **Not opened:** the full text of Ali et al.; 3GPP TR 38.821; Guier and Weiffenbach (1960), Guier (1963) and Hopfield (1963) on Transit refraction; the DORIS literature (not searched); the textbooks (Davidoff, Maral and Bousquet, Vallado, Seeber, Hofmann-Wellenhof); the classical narrowband criterion; the ARRL publications and Parsons (1996) on tuning; the in-force ITU-R P.531 (the edition read is superseded).
- **Not found:** measured ionospheric Doppler at 145 or 435 MHz on low-orbit passes; published second or third derivatives; Doppler tables for AO-10, AO-13, AO-40 and GreenCube; an error budget for amateur open-loop prediction; measured oscillator offsets of low-orbit transponders ([note 30][n30]).
- **Unexplained:** TR 38.811's 600 km rate and 10,000 km shift.
- **C's largest values are the largest found** in one week at one longitude plus a constructed pass, not proven maxima.
- **The tone-loss figures are signal loss** in a noiseless rectangular detector, not detection thresholds.
- **No receive geometry was tested.** The comparisons with reach and drift budget only set numbers side by side. What a receiver can estimate is for [note 65][n65].

## Open questions

1. Has shift, rate or the net zero been measured on a low-orbit transponder loop or link against a disciplined reference?
2. How large is the ionospheric term at 145.9 and 29 MHz on real passes, given that it does not scale between bands as geometry does?
3. For a predicted curve with a small δt, does the repository's unshaped rate bound apply, or a fitted offset and drift? The repository-context review found no statement ([section 3][repo-drift]).
4. At what hold length must a time-scale factor of up to 48 ppm over two hops be corrected explicitly?

[kin]: reviews/review-doppler-kinematics.md
[k1]: reviews/review-doppler-kinematics.md#1-one-hop-formulas-and-their-assumptions
[k2]: reviews/review-doppler-kinematics.md#2-how-good-is-the-closed-form-earth-rotation-and-pass-asymmetry
[k3]: reviews/review-doppler-kinematics.md#3-magnitudes-one-hop-circular-orbit
[k4]: reviews/review-doppler-kinematics.md#4-higher-derivatives
[k5]: reviews/review-doppler-kinematics.md#5-time-scale-effects-and-delay
[k6]: reviews/review-doppler-kinematics.md#6-bent-pipe-linear-transponders
[k7]: reviews/review-doppler-kinematics.md#7-relativistic-and-second-order-terms
[k8]: reviews/review-doppler-kinematics.md#8-atmospheric-contributions-to-the-doppler-itself
[k9]: reviews/review-doppler-kinematics.md#9-sensitivity-of-a-predicted-curve
[k-limits]: reviews/review-doppler-kinematics.md#what-this-review-could-not-establish
[kin-out]: reviews/scripts/review-doppler-kinematics-formula-check.out.txt
[calc-readme]: calc/README.md
[calc-out]: calc/doppler_pass_kinematics.out.txt
[tone-out]: calc/tone_loss_under_residual_doppler.out.txt
[repo]: reviews/review-matrix-modem-repository-context.md
[repo-wave]: reviews/review-matrix-modem-repository-context.md#1-waveform-facts
[repo-reach]: reviews/review-matrix-modem-repository-context.md#reach-and-grid-of-each-receive-geometry
[repo-drift]: reviews/review-matrix-modem-repository-context.md#3-drift-curvature-and-slew
[practice]: reviews/review-doppler-compensation-practice.md
[practice-conv]: reviews/review-doppler-compensation-practice.md#1-conventions-on-linear-transponders
[n20]: 20-orbit-prediction-and-timing-error.md
[n30]: 30-satellites-and-transponders.md
[n40]: 40-propagation-fading-and-noise.md
[n60]: 60-station-radio-clock-and-control.md
[n65]: 65-receiving-under-residual-doppler.md
[n70]: 70-compensation-routes-against-the-evidence.md
[ali]: https://doi.org/10.1109/26.662636
[tanash]: https://arxiv.org/html/2506.23817v1
[tr38811]: https://hscc.csie.ncu.edu.tw/38811.pdf
[liberg]: https://arxiv.org/abs/2010.04906
[vk3jed]: http://vkradio.com/doppler.html
[biddle]: https://www.amsat.org/wordpress/wp-content/uploads/2015/02/FDT-WA4SCA.pdf
[williamson]: https://www.amsat.org/?p=1084
[krogstad]: https://mail.amsat.org/archives/pipermail/amsat-bb/2013-May/044898.html
[estevez-2018]: https://destevez.net/?p=5979
[estevez-2019]: https://destevez.net/?p=6296
[larson]: https://doi.org/10.1088/0026-1394/44/6/007
[ashby]: https://doi.org/10.12942/lrr-2003-1
[p531]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.531-14-201908-S!!PDF-E.pdf
[ohta]: https://nipr.repo.nii.ac.jp/record/4243/files/KJ00000035946.pdf
[hopfield]: https://secwww.jhuapl.edu/techdigest/Content/techdigest/pdf/APL-V11-N04/APL-11-04-Hopfield.pdf

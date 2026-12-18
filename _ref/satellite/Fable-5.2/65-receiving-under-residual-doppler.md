# Receiving under residual Doppler: estimation limits, search structures and M-FSK loss

17 December 2026 · synthesis of three evidence reviews and the theoretical calculations in [`calc/`][calc]; no new web research · research only: no modem code changed

This note states what a weak-signal M-FSK receiver can and cannot do when the Doppler shift is mostly but not exactly predicted. It draws on the [estimation review][E] (**E**), the [repository-context review][R] (**R**), the observability results of the [orbit-refinement review][O] (**O**) and the calculation outputs. The Matrix Modem searches carrier offsets of ±31 Hz to ±9.5 kHz, depending on receive geometry, and allows an IC-7100 pair 0.6 to 1.8 Hz/s of drift. An uncompensated overhead pass at 435 MHz moves at 43 to 185 Hz/s. With a predicted curve removed, a timing error δt leaves an offset of (rate × δt) and a drift of (second derivative × δt): 16 Hz and 0.2 Hz/s per 0.1 s at 500 km, the size of oscillator terms already declared. Estimation bounds are rarely the limit; the search threshold, non-coherent combining loss and the near-degeneracy of time bias and constant offset on short arcs are. Nothing here is a design; options are in [note 90][n90].

## How to read the figures

- **Labels** are the reviews' own. `[derived]` values are theoretical; `calc/` figures are `[modelled]`; `[review inference]` marks a reviewer's heuristic; `[derived: …]` with arithmetic is done here. A "proven bound" is a closed form under its stated signal model.
- **One-way at 435 MHz** unless stated; one third at 145.9 MHz. Two hops are in [note 10][n10].
- **Sources differ slightly.** `calc/` uses 435.1 MHz and a rotating Earth; E (435.5 MHz) and O (435.65 MHz) ignore rotation: 159 against 156 Hz/s for a 500 km overhead pass.
- **Terms.** E/N₀ = C/N₀ × T; a *bin* is 1/T; δt is how early or late the predicted curve is, whatever the cause.

## What the receiver searches today

All `[documentation]` as read by R ([§2][r2], [§3][r3], [§5][r5]); replay results are synthetic.

| Receive geometry | Carrier offset reach |
| --- | --- |
| Reference 6.25 Hz lattice | ±31.25 Hz |
| Guarded coded MFSK | ±593.75 Hz |
| Wide-offset SSB rolling, 8 kHz | ±1,650 Hz; replays to ±1,193.6 Hz |
| Wide receive IF | ±3,500 Hz |
| Wide EME IF, 32 kHz | ±9,500 Hz; fixtures at ±5,750 Hz |

An IC-7100 pair is declared at ±144 Hz (144 MHz) and ±450 Hz (450 MHz) `[derived]` by R. A tone outside the radio's 250–3,500 Hz SSB passband cannot be found by searching.

| Oscillator class, pairwise ppb/s | Steady room | Indoor (Auto) | Rapid thermal |
| --- | ---: | ---: | ---: |
| Free-running crystal | 3.3 | 13.3 | 66.7 |
| CB SSB | 2.7 | 13.3 | 26.7 |
| IC-7100 | 1.0 | 4.0 | 16.7 |
| GPSDO XO / TCXO / OCXO, lock not verified | 0.5 / 0.4 / 0.2 | 5 / 4 / 2 | 20 / 20 / 10 |
| IC-7100 in Hz/s at 144 / 450 MHz | — | 0.58 / 1.8 | 2.4 / 7.5 |

The 0–1,000 Hz/s Slew override is an input bound, not a capability: the largest rate exercised is one synthetic 70 Hz/s ramp.

| Structure | Assumes | Stated cost or limit |
| --- | --- | --- |
| [Chord search][mm-slew] (unshaped slew) | at most S Hz/s, any shape | departure up to S·T/2 over a word T |
| [Quadratic path][mm-curved] | centre, slope, curvature | up to 7,936 cells per tone; about nine times the work; historical experiment only |
| Sub9 transform across tone sums | linear drift templates | about 1.6 dB in one simulation |
| UTC address search | ±6 s; 2.048 s launch grid | UTC is the computer's system clock |
| Sample-clock slip | static ±100 ppm; nine trials on coded MFSK | one case took 1.40–1.47 s of work per second `[measured]`, one processor |

The satellite numbers beside them, at 435.1 MHz one-way `[modelled]` ([kinematics Table 3][kin]):

| Case | Peak rate | A 12.8 s word moves / leaves its best line / its best parabola by | Residual, δt = 0.1 s | δt = 1 s |
| --- | ---: | --- | --- | --- |
| Moderate: 1175 × 1510 km (RS-44-like), 87° pass | 53 Hz/s | 678 / 3.4 / 0.08 Hz | 5.3 Hz, 0.025 Hz/s | 53 Hz, 0.25 Hz/s |
| Severe: 500 km, 88° pass | 159 Hz/s | 2,028 / 27 / 1.8 Hz | 16 Hz, 0.20 Hz/s | 159 Hz, 2.0 Hz/s |
| Worst: 250 × 6000 km, perigee overhead (hypothetical) | 421 Hz/s | 5,271 / 163 / 24 Hz | 42 Hz, 1.2 Hz/s | 420 Hz, 12 Hz/s |

The δt values are illustrations; real sizes are in [note 20][n20].

- **Uncompensated rates are tens to hundreds of times the IC-7100 allowance.** Overhead rates run from 43 Hz/s (1450 km) to 185 Hz/s (400 km), about 40 % of that on 10–20° passes ([`calc/`][calc]). The Auto 4 ppb/s is 1.74 Hz/s at 435.1 MHz: a ratio of 25 to 106, and 168 to 242 for the low-perigee examples `[derived: rate ÷ 1.74]`.
- **The unshaped bound overcharges a smooth curve.** At 159 Hz/s, S·T/2 is 407 Hz for a 5.12 s word `[derived: 159 × 5.12 ÷ 2]`; the curve leaves its best line by 4.3 Hz. R notes that the repository does not say which treatment fits a known trajectory.
- **Residual rates are not.** Residual drift stays under 1.74 Hz/s while δt is below about 0.86 s at 500 km, 6 s on the RS-44-like orbit and 0.14 s in the worst case `[derived: 1.74 ÷ 2.03, 0.28 and 12.3 Hz/s²]`. The residual offset leaves the ±31.25 Hz reach beyond δt ≈ 0.2 s at 500 km `[derived: 31.25 ÷ 159]` and adds to the oscillators' constant.

## Estimation bounds, thresholds and search size

**Proven bounds (Cramér–Rao).** For a known, unmodulated, phase-continuous tone in white noise observed for T: σ_f ≥ 0.390/(T·√(E/N₀)) and σ_r ≥ 3.02/(T²·√(E/N₀)), which is 7.0 mHz and 11 mHz/s at 14 dB-Hz over 5 s `[derived]` ([E §2][e2], [script][eout]). They hold only above the threshold below, and a data-bearing M-FSK signal does not offer them directly.

**Search threshold.** Below a critical energy the estimator picks a noise peak, with a probability set by E/N₀ and the number of independent cells searched `[documentation]` ([Vilnrotter 1988][vil88]). E/N₀ needed in one coherent cell, dB:

| Independent cells | Noise wins 1 % | 0.1 % |
| ---: | ---: | ---: |
| 256 | 12.4 | 13.5 |
| 10⁴ | 13.6 | 14.6 |
| 10⁶ | 14.7 | 15.6 |
| 10⁸ | 15.6 | 16.3 |

`[derived]` ([E §2.2][e22]) for a peak-pick in white noise: about 0.5 dB per tenfold increase in cells. Splitting the same energy over K non-coherently summed cells adds 2.1 dB at K = 10 and 6.7 dB at K = 200 `[derived]`: the price of a residual that is not pinned down.

**Grid steps and growth.** For a coherent window T, frequency steps of 0.17/T, 0.52/T and 0.88/T and rate steps of 1.3/T², 4.1/T² and 6.9/T² hold the worst-case loss in each dimension to 0.1, 1 and 3 dB `[derived]` ([E §2.3][e23]). A blind search over ±3 kHz and ±300 Hz/s at 1 dB steps has 7.3 × 10³ cells for T = 0.16 s and 3.7 × 10⁹ for 13 s: it grows as T³ while the 1 % threshold rises only from 13.5 to 16.1 dB. Finding frequency and rate afresh every second takes about 15 dB-Hz before implementation loss `[derived]` ([E §2.4][e24]).

**Prediction shrinks the search far more than the threshold.** In E's illustration (160 ms tones, a 13 s word, 500 km overhead) a blind search has about 7.6 × 10⁸ hypotheses per word and timing hypothesis; with δt within ±0.4 s and a constant within ±500 Hz it has 5.5 × 10³, and one pair serves every word of the pass. The threshold differs by at most about 2.5 dB, the computation by five orders of magnitude `[review inference]` ([E §7.4][e74]).

**Fast chirp estimators.** The cubic phase function and the high-order ambiguity function replace the joint search by one-dimensional searches on products of shifted copies of the signal; the multiplication raises the threshold. A threshold of −2 dB per sample at 257 samples is reported for the cubic phase function (second-hand: [Wang 2008][wang08] citing O'Shea; the review does not say how it was obtained), and one simulation breaks down near 2 and 6 dB at 129 samples `[modelled]` ([Wang 2010][wang10]): 22–27 dB integrated, against about 14 dB for an exhaustive dechirp-and-FFT search. The gap of roughly 8 to 13 dB is `[review inference]`, because the threshold definitions differ ([E §3.2][e32]).

## Non-coherent M-FSK under static offset and drift within a tone

Two tables measure different things and agree where they overlap.

- **[`calc/` tone loss][tl]:** the share of one tone's energy left in the best-centred bin of a rectangular detector, noise ignored `[modelled]`.
- **E §6.2:** the extra E_s/N₀ needed to hold a 10⁻² symbol error rate (uncoded, hard decisions, perfect timing, both neighbouring tones in use), including leakage into neighbouring detectors. `[derived]` from the equations of [Hinedi, Simon and Raphaeli 1995][hin95]; the paper's plots could not be recovered to check, and the drift rows are E's extension ([E §6][e6]).

| Error | Own-cell energy loss (both sources) | E, spacing = tone rate | E, spacing = twice the tone rate |
| --- | ---: | ---: | ---: |
| Static, 0.25 bin | 0.91 dB | 1.3–1.7 | 0.95–1.0 |
| Static, 0.4 bin | 2.42 | 7.6–8.3 | 2.6–2.8 |
| Static, 0.5 bin | 3.92 | error floor | 4.3–4.7 |
| Drift sweeping 2 bins in a tone (β = 2) | 0.97 | 1.5–2.0 | 0.98–1.02 |
| Drift sweeping 4 bins (β = 4) | 4.04 | 13.5–14.3 | 4.7–5.3 |

So "4.0 dB at β = 4" (`calc/`) and "4.7 to 14 dB" (E) are one sweep under two definitions. Where spacing equals the tone rate, as in the reference one-cell tone (6.25 Hz, 160 ms), the loss is a cliff; at twice the tone rate little beyond the own-cell loss remains. Coding changes the absolute requirement, not the own-cell loss `[review inference]`.

Own-cell loss for the modem's tone lengths, dB ([tone-loss Table 3][tl], `[modelled]`):

| Tone (bin) | 0.2 Hz/s | 2 Hz/s | 53 Hz/s | 160 Hz/s | Quarter bin |
| --- | ---: | ---: | ---: | ---: | ---: |
| 16 ms (62.5 Hz) | 0.00 | 0.00 | 0.00 | 0.00 | 15.6 Hz |
| 64 ms (15.625 Hz) | 0.00 | 0.00 | 0.01 | 0.10 | 3.9 Hz |
| 160 ms (6.25 Hz) | 0.00 | 0.00 | 0.44 | 4.24 | 1.56 Hz |
| 1.28 s (0.78 Hz) | 0.03 | 2.66 | 20.0 | 24.5 | 0.20 Hz |
| 10.24 s (0.098 Hz) | 13.1 | 23.0 | over 25 | over 25 | 0.024 Hz |

The first two rates are residuals for δt of about 0.1 s and 1 s at 500 km; the others are the uncompensated moderate and severe peaks. The last column is the static error costing 0.9 dB `[derived: 0.25/T]`.

- **Uncompensated, inside a tone.** No loss up to 64 ms. A 160 ms tone at 156–160 Hz/s loses 4.2 dB of its own energy, or 14 dB in E's terms at spacing 1/T. Longer holds fail.
- **Uncompensated, across tones.** Short tones move the problem without removing it: at 500 km a 16 ms tone's quarter bin is crossed in 0.1 s `[derived: 15.6 ÷ 159]`.
- **Residual, inside a tone.** Negligible up to 0.32 s at δt = 1 s. A 10.24 s hold loses 13 dB even at 0.1 s unless drift is among the hypotheses.
- **Residual, across a word.** 16 Hz per 0.1 s of δt is 2.5 bins of the reference profile, so the offset has to be found. In a 12.8 s word at 500 km a per-word offset alone leaves a walk of 1.3 Hz (δt = 0.1 s) and 12.9 Hz (1 s); an offset and a drift leave 0.14 and 1.4 Hz ([Table 3][kin]).

## The Mars landing tone links are the closest precedent

| Item | Value | Label |
| --- | --- | --- |
| Signal | one of 256 tones for 10 s, phase-modulated on an 8.4 GHz carrier that keeps half the power | `[documentation]` |
| Dynamics | rate up to 700–1,200 Hz/s, unknown; second derivative −25 to +40 Hz/s² | `[documentation]` |
| Detector | remove each hypothesised rate; average short-FFT powers over 1–2 s; take the largest cell with no threshold; track with a reduced search; pick the largest of 256 tone cells | `[documentation]` |
| Entry-stage grid | 20 Hz bins over 1 s; acquisition ±800 Hz/s in 80 Hz/s steps; tracking ±20 Hz/s in 5 Hz/s steps; tones in 10 Hz bins over 10 s | `[documentation]` |
| Thresholds | about 7 % missed acquisitions at 15.5 dB-Hz in the carrier (570,000 cells); 99 % tone detection at about 13 dB-Hz total | `[modelled]` |
| Ground tests | tracking limit 19.5 dB-Hz total; implementation loss 1.1–2.2 dB | `[measured]`, test facility, simulated dynamics |
| Flight | carrier and all entry and descent tones received in real time | `[measured]`, two landings, 2004 |

From [Satorius et al. 2003][sat03] and [Taylor et al. 2005][tay05] through [E §4.3][e43]. The figures do not transfer directly ([E §4.5][e45]):

1. **A residual carrier with half the power did the tracking.** The modem sends one tone at a time and no carrier.
2. **10 s tones.** At equal C/N₀ a 160 ms tone holds 18 dB less energy and a 16 ms tone 28 dB less `[derived: 10·log₁₀(10/0.16); 10·log₁₀(10/0.016)]`. Even the 13 dB-Hz figure carries about 7 dB of non-coherent loss, because the carrier estimate was good only to 5–10 Hz `[derived]`.
3. **Different dynamics.** The Mars rate was unknown, though smaller in fractional terms (83–143 ppb/s against 359 ppb/s at 500 km) `[derived]`. A LEO pass is mostly known, which turns tracking into fitting a small residual.

E judges four things transferable `[review inference]`: the structure, a grid of a quarter to half a bin of walk across the combining interval, the weak dependence of threshold on hypothesis count, and 1–2 dB of implementation loss.

## What other narrowband systems tolerate

| System | Drift or offset tolerated | Label |
| --- | --- | --- |
| WSPR | ±4 Hz of linear drift across 110.6 s; that is 0.036 Hz/s `[derived]` | `[documentation]`, [source code][wsprd] |
| Q65 | up to 267 Hz in 12.75 s, about 21 Hz/s | `[documentation]` ([guide][wsjtx25]); rate `[derived]` |
| FT8 through a low-orbit transponder | 24 of 33 periods decoded at about 0.11 Hz/s of residual drift | `[documentation]`, repository record ([R §9][r9]); one operator, one satellite |
| LR-FHSS receiver designs | 400 Hz/s; 80 ppm sampling offset | `[modelled]` ([Jung et al. 2024][jung24]) |
| NB-IoT over satellite | the terminal removes Doppler and delay from its position and the broadcast ephemeris | `[documentation]` ([Liberg et al. 2020][lib20]) |

The other rows are from [E §5][e5] and [E §6.4][e64]. E reads the largest documented WSJT-family drift compensation, about 21 Hz/s, as an order of magnitude below a LEO pass at 435 MHz `[review inference]`. Against `calc/` it is 8 to 9 times below the 400–500 km overhead passes and 2 to 3 times below the 1175–1510 km ones `[derived: 159 and 185 ÷ 21; 43 and 56 ÷ 21]`. Every system whose symbols are long enough for the rate to matter either predicts and removes the Doppler at the terminal or widens the bin `[review inference]`.

## The residual has few parameters per pass

**Model.** If the predicted curve f_D is right in shape but wrong in time by δt, residual(t) = f_D(t + δt) − f_D(t) + f₀ ≈ δt × rate(t + δt/2) + f₀, where f₀ collects constant oscillator and translation offsets; the linear form is good to 0.004 Hz for δt = 1 s `[derived]` ([E §7.1][e71]). Cross-track and radial errors add terms of another shape: per kilometre, 22 Hz for station position along the track and 10 Hz for orbit height at 500 km, against 159 Hz per second of δt `[modelled]` ([kinematics Table 4][kin]). They count as smaller because prediction error is reported to lie mostly along the track `[modelled; one-satellite experiment]` ([Khairallah and Kassas 2024][kk24]).

**Time bias and constant offset are nearly one quantity on a short arc.**

| Calculation | Case | Correlation of δt with f₀ |
| --- | --- | --- |
| E: known carrier, phase fitted coherently; 500 km overhead | arcs of 13 / 60 / 240 / 600 s | +1.0000 / +0.9997 / +0.985 / +0.948 |
| O: independent 1 s frequency samples; 800 km, whole pass | peak elevation 80° / 45° / 15° | −0.68 / −0.77 / −0.96 |

`[derived]` ([E script table E3][eout]; [O script table 2b][oout]). The two differ in sign convention, in what is fitted, in height and in arc; they agree on the finding. Near closest approach the Doppler curve is almost a straight line, so a time shift looks like a constant offset; the two separate only through the curved shoulders of the pass. Inside ±30 s of closest approach the time-bias uncertainty is 12 to 350 times worse than over a full pass ([O §1.2][o12]). With one frequency estimate per 13 s word good to 0.5 Hz, the bound on δt is 28 ms over 60 s and 1.6 ms over 600 s ([E §7.3][e73]).

**A slow oscillator drift hides elsewhere.** Cross-track offset, orbit height and linear oscillator drift are almost one quantity (correlations 0.98 to 1.00) `[derived]` ([O §1.2][o12]). One satellite's beacon drifted 600–800 Hz within a pass, about 1.2 Hz/s `[measured]`, two passes ([O §5.3][o53]; [note 30][n30]). A station clock or latency error cannot be told from an along-track time bias ([O §5.6][o56]).

**Precedents.** Satellite laser ranging distributes one time bias per satellite and prediction set: −1 to +28 ms for two well-tracked satellites ([Wood and Gurtner][wg]) and −1.95 to +1.90 s (median magnitude 0.19 s) over 52 passes of a poorly tracked low satellite `[measured]` ([Kim et al. 2015][kim15]; [O §3][o3]). Element sets have been shifted in time from Doppler alone, by 2 s and 7 s for one CubeSat `[measured]` ([Oda et al. 2008][oda08]). No opened source fits "δt × rate curve + constant" to a communications signal `[review inference]` ([E §7.2][e72]).

**What this allows, as a statement and not a design.** The unknowns per pass are few: a constant offset, a time bias, and possibly a slow drift of the translation oscillator. The unknowns per word, if nothing is carried between words, are an offset and a drift. One word cannot separate the per-pass pair.

## When the time scale matters

Radial motion compresses or stretches the whole signal by the same fraction as a carrier on that hop: up to ±24 ppm one-way and ±48 ppm through a transponder with co-located stations `[modelled]` ([`calc/`][calc]).

| One-way, 400 km overhead | Value | Against the modem |
| --- | ---: | --- |
| Delay rate | 24.1 µs/s | 3.9 µs per 160 ms tone |
| Slip over a 13 s word | 313 µs | 0.2 % of a 160 ms tone; 2.0 % of a 16 ms tone |
| Delay swing, horizon to closest approach | 6.3 ms (8.3 ms at 800 km) | 4–5 % of a 160 ms tone; 40–50 % of a 16 ms tone |

`[derived]` ([E §8][e8]); swing percentages `[derived: 6.3 and 8.3 ms ÷ tone length]`.

- **Against the existing allowance.** ±24 to ±48 ppm is inside the static ±100 ppm sample-clock allowance, which R identifies as the mechanism that would absorb it `[review inference]`. The Doppler part changes sign through a pass and shares the allowance with the sound cards.
- **Within a word** the slip is negligible for 64–160 ms tones and small for 16 ms tones. **Across a pass** it is not: timing carried between words needs the predicted delay, which the same orbit data supplies.
- **Treating Doppler as a frequency shift** is adequate while B·T·(ṙ/c) is much less than 1: it is 0.78 for 2.5 kHz of audio over 13 s and 0.03 for 100 Hz. The working form is E's; no opened source states the constant.

## What the evidence allows, and the repository's gaps

Read against the project's stated preferences ([R §10][r10]), without choosing a design:

- **Adapt at the receiver before changing the transmit format.** Every loss above arises in how the receiver projects and combines tones. For the residuals tabulated, the loss inside tones up to 0.32 s is negligible; holds of 1.28 s and longer are where residual drift costs decibels.
- **Evaluate hypotheses inside the decode.** Dechirping before the FFT needs new FFTs for every hypothesis; summing spectra along drift lines reuses them, at about 0.45 dB when the drift inside one FFT is held to a quarter bin `[documentation]` ([Lanyi and Kahn 1997][lk97]; [E §3.4][e34]). E judges radar's coherent summation along a hypothesised trajectory to be the same operation as a transform across gathered tone values `[review inference]` ([E §3.3][e33]).
- **Uniform modest loss over drastic failure.** Hypothesis count costs about 0.5 dB per decade, and a grid step bounds the worst case. The cliffs are the M-FSK error floor at half a bin and the thresholds of the product-type estimators.
- **No computational ceiling from an outer loop.** The 7.6 × 10⁸ blind count describes an outer loop; E did not study computation or false alarms across timing and address hypotheses, so no count here is a ceiling.

R's [gaps][rgaps] that bear on this:

1. **No search structure for a supplied trajectory with a small residual**; the structures cover an unknown bounded rate or an unknown quadratic.
2. **No allowance for a time-varying common offset**; today it could only be folded into oscillator-side declarations.
3. **No handling of time-base scaling from radial motion.**
4. **No per-profile C/N₀ table**, only a provisional, uncalibrated model giving 17.4 and 15.9 dB-Hz for one and two copies of the flat reference profile ([R §6][r6]). No loss in this note can yet be turned into a margin.

## What this note does not establish

- **The estimation classics were seen as abstracts only** (Rife and Boorstyn, Peleg and Porat, Djurić and Kay, Abatzoglou, Xia, O'Shea). The bounds come from E's own derivation and the appendix of JPL Publication 88-21, which was read. No source on fractional Fourier, Radon–Wigner or Hough methods was opened ([E, limits][egaps]).
- **No threshold for this modem.** The M-FSK tables are uncoded, hard-decision, perfect-timing figures without fading; the search thresholds assume independent cells and an unmodulated tone. Neither describes coded, keyed-phase words with 1,024 hypotheses. What reaches an omnidirectional station is in [note 50][n50].
- **The size of the fast-estimator gap** under one threshold definition.
- **Later Mars tone links** (Mars Science Laboratory, Juno, Mars 2020): abstracts or pre-flight documents only.
- **Not reached:** Argos, Kinéis and Cospas-Sarsat receivers, ultra-narrowband signals under Doppler rate, and the drift search ranges of JT65, JT9, FT8 and FT4.
- **Two hops.** No signal-processing source treats a linear amateur transponder; every table here is one-way.
- **Whether δt and f₀ suffice.** Cross-track, radial and ionospheric residuals were not computed; the observability figures bound random error only, with a steady oscillator.
- **Anything measured on this modem** at these rates; hypothesis counts are not costs.
- **This note opened no primary source** and re-ran no script.

## Open questions

1. What C/N₀ does each profile need for a ten-bit word, and what does a family of (δt, f₀) or (offset, drift) hypotheses add once dependence between cells is counted?
2. For real element sets and both hops, what remains after the best δt and f₀, and can a third per-pass parameter be told from translation-oscillator drift?
3. How constant is f₀ through a pass, and is δt constant when part of it is station latency or stepped tuning ([note 60][n60])?
4. Which existing structure fits a supplied trajectory: the unshaped S·T/2 bound, the quadratic path, or neither?
5. Does an estimate carried between words lower the per-word threshold in practice, and how is a wrong carried estimate kept from causing a drastic failure?
6. Do the 1–2 dB implementation losses measured on 10 s tones carry over to 16–160 ms tones?

[calc]: calc/README.md
[kin]: calc/doppler_pass_kinematics.out.txt
[tl]: calc/tone_loss_under_residual_doppler.out.txt
[E]: reviews/review-doppler-estimation-signal-processing.md
[R]: reviews/review-matrix-modem-repository-context.md
[O]: reviews/review-orbit-refinement-from-measurements.md
[eout]: reviews/scripts/review-doppler-estimation-signal-processing-bounds.out.txt
[oout]: reviews/scripts/review-orbit-refinement-from-measurements-doppler-observability.out.txt
[e2]: reviews/review-doppler-estimation-signal-processing.md#2-estimation-bounds-and-thresholds
[e22]: reviews/review-doppler-estimation-signal-processing.md#22-thresholds
[e23]: reviews/review-doppler-estimation-signal-processing.md#23-cost-of-the-maximum-likelihood-search
[e24]: reviews/review-doppler-estimation-signal-processing.md#24-what-this-means-at-14-to-20-db-hz
[e32]: reviews/review-doppler-estimation-signal-processing.md#32-product-type-estimators
[e33]: reviews/review-doppler-estimation-signal-processing.md#33-radar-long-time-coherent-integration
[e34]: reviews/review-doppler-estimation-signal-processing.md#34-incoherent-alignment-along-drift-lines
[e43]: reviews/review-doppler-estimation-signal-processing.md#43-mars-exploration-rovers-2003-to-2004
[e45]: reviews/review-doppler-estimation-signal-processing.md#45-what-transfers-to-a-leo-m-fsk-link-and-what-does-not
[e5]: reviews/review-doppler-estimation-signal-processing.md#5-leo-narrowband-iot-literature
[e6]: reviews/review-doppler-estimation-signal-processing.md#6-non-coherent-m-fsk-under-frequency-error-and-drift
[e64]: reviews/review-doppler-estimation-signal-processing.md#64-the-wsjt-family
[e71]: reviews/review-doppler-estimation-signal-processing.md#71-the-model
[e72]: reviews/review-doppler-estimation-signal-processing.md#72-what-the-literature-uses
[e73]: reviews/review-doppler-estimation-signal-processing.md#73-magnitudes
[e74]: reviews/review-doppler-estimation-signal-processing.md#74-hypothesis-counts
[e8]: reviews/review-doppler-estimation-signal-processing.md#8-time-scale-doppler
[egaps]: reviews/review-doppler-estimation-signal-processing.md#what-this-review-could-not-establish
[r2]: reviews/review-matrix-modem-repository-context.md#2-carrier-frequency-offset-what-is-searched-today
[r3]: reviews/review-matrix-modem-repository-context.md#3-drift-curvature-and-slew
[r5]: reviews/review-matrix-modem-repository-context.md#5-timing
[r6]: reviews/review-matrix-modem-repository-context.md#6-link-planner-inputs-and-energy-thresholds
[r9]: reviews/review-matrix-modem-repository-context.md#9-what-is-already-written-about-satellites-moving-platforms-and-hzs-rates
[r10]: reviews/review-matrix-modem-repository-context.md#10-stated-design-preferences-that-would-constrain-a-satellite-mode
[rgaps]: reviews/review-matrix-modem-repository-context.md#gaps-and-ambiguities-found
[o12]: reviews/review-orbit-refinement-from-measurements.md#12-what-one-pass-determines-a-linearised-calculation
[o3]: reviews/review-orbit-refinement-from-measurements.md#3-the-laser-ranging-time-bias
[o53]: reviews/review-orbit-refinement-from-measurements.md#53-separating-oscillator-behaviour-from-orbital-doppler
[o56]: reviews/review-orbit-refinement-from-measurements.md#56-station-timing
[mm-slew]: ../../../docs/matrix-modem.md#carrier-slew-without-a-prescribed-shape
[mm-curved]: ../../../docs/matrix-modem.md#curved-carrier-search-for-longer-words
[n10]: 10-doppler-over-a-pass.md
[n20]: 20-orbit-prediction-and-timing-error.md
[n30]: 30-satellites-and-transponders.md
[n50]: 50-link-budget-coexistence-and-rules.md
[n60]: 60-station-radio-clock-and-control.md
[n90]: 90-possible-implementations.md
[vil88]: https://ntrs.nasa.gov/citations/19890011016
[sat03]: https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf
[tay05]: https://descanso.jpl.nasa.gov/DPSummary/MER_article_cmp20051028.pdf
[lk97]: https://ipnpr.jpl.nasa.gov/progress_report/42-129/129E.pdf
[wang08]: https://doi.org/10.1109/TSP.2007.916144
[wang10]: https://doi.org/10.1109/TSP.2009.2034939
[hin95]: https://doi.org/10.1109/26.380125
[wsprd]: https://raw.githubusercontent.com/saitohirga/WSJT-X/master/lib/wsprd/wsprd.c
[wsjtx25]: https://wsjt.sourceforge.io/WSJTX_2.5.0_MAP65_3.0_Quick_Start.pdf
[jung24]: https://arxiv.org/abs/2403.14154
[lib20]: https://doi.org/10.1109/MCOMSTD.001.2000004
[kk24]: https://doi.org/10.1109/TAES.2023.3325797
[wg]: https://ilrs.gsfc.nasa.gov/lw13/docs/papers/auto_wood_1m.pdf
[kim15]: https://ilrs.gsfc.nasa.gov/2015_Technical_Workshop/docs/papers/P4.1_KimYoungRok_paper.pdf
[oda08]: https://www.jstage.jst.go.jp/article/stj/7/0/7_0_33/_article/-char/en

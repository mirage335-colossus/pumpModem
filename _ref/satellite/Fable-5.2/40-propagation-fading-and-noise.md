# Propagation, fading and noise: what the channel does beyond the orbital Doppler

17 December 2026 · synthesis of evidence reviews and their script outputs, with no new web research · research only: no modem code changed

Built from [review-propagation-fading-scintillation][pf] (PF) in full with its [script output][pf-out]; the atmospheric-Doppler section of [review-doppler-kinematics][dk] (DK); the attitude, antenna and polarisation facts of [review-linear-transponder-satellites][lt] (LT); the noise inputs of [review-link-budget-and-operating-rules][lb] (LB); and the spread declaration, planning rule and receiver branches in [review-matrix-modem-repository-context][rc] (RC).

On a quiet mid-latitude pass the ionosphere barely touches a narrowband tone at 146 or 436 MHz. **What fades the signal then is slow and deep: satellite rotation, Faraday rotation at 2 m, ground reflections and the antenna pattern, all below about 1 Hz, over a 2 m noise floor that differs by nearly 20 dB between sites.** At the other extreme stands one measured pass: Rayleigh fading of 40–45 dB peak to peak, with fades 50–80 ms long, seen from a mid-latitude site looking north at about 8° elevation in the storm of 4 August 1972. Eleven selected equatorial passes at solar maximum gave one-sigma Doppler spreads of 4.9 Hz at 137.7 MHz and 1.6 Hz at 413 MHz at the 95th percentile. **Low-orbit fading is far faster than geostationary guidance says, because the satellite sweeps the line of sight through the ionosphere at kilometres per second.** The modem declares a full two-sigma width and needs a spacing of at least twice it. On that reading the disturbed cases exclude the 6.25 Hz lattice, and no existing spread entry describes several hertz of Doppler without delay. Every quantitative low-orbit measurement found dates from 1971–1989 or 2005–2006. The orbit's own Doppler is in [note 10][n10]; link margins are in [note 50][n50].

## How to read the figures

- **Labels** are the reviews' own (`[measured]`, `[derived]`, `[modelled]`, `[standard]`, `[documentation]`, `[operator report]`, `[review inference]`) and cover the figures before them in a sentence, bullet or table row. *Derived here* marks arithmetic done in this note.
- **Links** give the review's abbreviation and section. LEO is low orbit; GEO is geostationary or quasi-stationary. Each scintillation figure carries one of the two and its frequency.
- **Terms.** *S4* is the scintillation index of received power: below 0.3 weak, above 0.6 strong, 1 for Rayleigh fading `[standard]`. *τ0* is the decorrelation time of the complex signal. A Gaussian Doppler spectrum has a one-sigma width of 1/(π·τ0·√2), and its two-sigma width is twice that. One *TECU* of electron content is 10^16 electrons/m², so 100 TECU is 10^18. The *pierce point* is where the line of sight crosses a thin ionospheric shell at 350 km. *Kp* is the planetary index of geomagnetic disturbance. Invariant, dip and geomagnetic latitudes are magnetic coordinates, not geographic ones. "p-p" is peak to peak.
- **Tiers** (moderate, severe, worst) are the review's columns, not probabilities.

## Low-orbit fading is fast because the line of sight moves at kilometres per second

The time scale of scintillation is set by how fast the path crosses the irregularities: the satellite's scan at about 1.5–5 km/s for a low orbit, plasma drift at 0.03–0.3 km/s for a geostationary path `[derived; drift measured on GEO paths]`. Weak-scatter fading is dominated by structure near the Fresnel scale √(λ·z), where z is the reduced distance to the irregularities, and its spectrum flattens below a corner frequency equal to the scan speed divided by that scale `[standard physics]` ([PF §1.3][pf-13]).

| Overhead pass, 10° to 85° elevation | 500 km | 800 km | 1,340 km |
|---|---|---|---|
| Scan speed across the path (km/s) | 2.39–5.31 | 1.99–3.25 | 1.48–1.87 |
| Fresnel scale at 145.9 MHz (m) | 786 → 465 | 1,097 → 637 | 1,282 → 730 |
| Fresnel scale at 435.6 MHz (m) | 455 → 269 | 635 → 369 | 742 → 423 |
| Corner frequency at 145.9 MHz (Hz) | 3.0–11.4 | 1.8–5.1 | 1.3–2.6 |
| Corner frequency at 435.6 MHz (Hz) | 5.3–19.7 | 3.1–8.8 | 2.2–4.4 |

All `[derived]`: circular orbit, thin shell at 350 km ([script §2][pf-out]). A side pass scans faster: 2.8 against 1.6 km/s at 10° for 1,340 km `[derived]`. A path that scans along field-aligned irregularities sees less: effective speeds of 200–1,630 m/s, mean 730 m/s, were fitted over Kwajalein `[measured; set D below]`. In strong scatter the spectrum broadens well beyond the corner frequency.

- ITU-R P.531-16 gives a fading rate of roughly 0.1–1 Hz, with spectra from a geostationary satellite at 4 GHz `[standard; GEO, 4 GHz]` ([P.531-16][src-p531]). The one disturbed LEO pass measured in detail had fade rates of 9.2 Hz at 150 MHz and 7.2 Hz at 400 MHz `[measured; LEO; one pass]` ([PF §2.2][pf-22]).
- GEO decorrelation times fell to about 0.1 s at 244 MHz in intense events `[measured; GEO]`, against 24–60 ms at 137–150 MHz on LEO paths. The review puts the ratio for the same irregularities at 5–30 `[review inference]` ([PF §2.3][pf-23]).
- The corner frequency rises only as the square root of frequency: 1.73 times from 145.9 to 435.6 MHz `[derived]`.

## Ionospheric scintillation runs from negligible to Rayleigh fading

### The measurements and their age

| Key | Source | Path | MHz | Place and period | Passes |
|---|---|---|---|---|---|
| A | [Crane 1974][src-crane] | LEO near 1,000 km, one-way, 15 samples/s | 150, 400 | Millstone Hill, Massachusetts (invariant latitude 56°), January 1971 – March 1973 | 2,471 for statistics; one in detail: 4 August 1972, Kp 8, through the auroral region below 10° elevation |
| B | [Fremouw et al. 1981][src-fremouw] | LEO, Wideband satellite near 1,030 km | 138 | Poker Flat, Alaska, May 1976 – February 1979 | 1,043 |
| C | [Mokole 1991][src-mokole] | LEO, Wideband, one-way | 137.67, 413.02 | Kwajalein 1979 (solar maximum, near midnight); Ancon, Peru, 1977 (near solar minimum) | 11 selected at Kwajalein; selection rule and sample counts not stated |
| D | [Rogers et al. 2009][src-rogers] | LEO target at 767 km, two-way radar, above 20° | 158, 422 | Kwajalein, 2005–2006, 20:51–22:31 local time, solar minimum | 5 |
| E | [Basu et al. 1988][src-basu-hilat] | LEO, HiLat near 800 km | 137 | Tromsø, 1984–1985, Kp under 3.5, solar minimum | not stated |
| F | [Kersley et al.][src-kersley] | LEO navigation satellites | 150 against 400 | Lerwick, Shetland (60.1° N), from July 1987 | over 13,500; numbers only in contour plots |
| G | [Basu, MacKenzie and Basu 1988][src-basu-geo] and related reports | GEO and quasi-stationary | 137–257; 1,500 | Auroral, polar and equatorial sites, 1978–1986 | long-term statistics |
| H | [ITU-R P.618-14][src-p618], Table 2 (2023) | not stated | 100–1,000 | "mid-latitude"; sites and years not stated | not stated |

All quantitative LEO data are from 1971–1989 and 2005–2006. A P.531-16 figure shows LEO S4 at 150 and 400 MHz in the storm of 30 October 2003, but the review did not extract its values. The measurement frequencies are near-direct proxies for the amateur bands (weak-scatter S4 factors of 0.88–1.04); the 250 MHz GEO data are not `[derived]` ([PF §2.2][pf-22]; [§2.3][pf-23]; [§2.4][pf-24]).

### Quiet mid-latitude

- **H, interpolated:** 2.8 dB exceeded for 1 % of the time and 11.7 dB for 0.1 % at 145.9 MHz; 0.3 and 1.3 dB at 435.6 MHz `[derived from a standard table]`. The review reads this as an order of magnitude, not a LEO statistic ([PF §2.1][pf-21]).
- **A:** in the 44–46° invariant-latitude band scintillation was too rare (0–2 passes per three-hour local-time bin outside 21–24 h) to show a daily trend `[measured; LEO, 400 MHz]`.
- **Fade duration, decorrelation time and Doppler spread:** no measurement found.

### Disturbed mid-latitude: a low poleward pass looks through the auroral ionosphere

- **Geometry.** The line of sight reaches the shell 1,224 km away at 10° elevation and 1,580 km at 5°. From 50° geomagnetic latitude, a path looking north at 10° samples near 61° `[derived]` ([PF §1.2][pf-12]). The scintillation boundary moved from about 65° dip latitude at Kp 0 to about 55° at Kp 7 near midnight in Alaska `[measured; second-hand]` ([PF §2.7][pf-27]).
- **The 1972 pass (A):** 40 dB p-p at 150 MHz and 45 dB at 400 MHz; Rayleigh statistics at 150 MHz; a mean time more than 3 dB below the mean level of 0.05 and 0.08 s, at the limit of the sampling; fade rates of 9.2 and 7.2 Hz; spectra flat to the 7.5 Hz Nyquist limit, so their width was not resolved; the two frequencies uncorrelated `[measured; LEO; one pass]`. These convert to one-sigma widths of at least 2.6–3.5 and 2.0–2.2 Hz and to τ0 of at most about 60–110 ms `[derived; bounds]` ([PF §2.2][pf-22]).
- **Weak scatter in set A:** correlation times near 0.8 s at 150 MHz and 0.5 s at 400 MHz `[measured; few passes]`.
- **Equatorial structure reaching mid-latitudes:** a 2021 survey found nine storms (Kp about 7) with observable mid-latitude GNSS scintillation, most resembling a poleward extension of equatorial structure `[measured; second-hand; L band]` ([Mrak et al. 2023][src-mrak]).

### Auroral and polar

- **B:** night-time seasonal mean S4 of 0.15–0.47; above 0.3 for 10–68 % of the time; rms phase of 0.6–2.5 rad with a 10 s detrend, rising with solar activity `[measured; 1,043 passes; table partly uncertain]`.
- **E:** rms phase above 5 rad in the 65–67.5° invariant-latitude band on quiet nights at solar minimum, with a much weaker S4 enhancement `[measured]`.
- **A:** S4 above 0.2 at 400 MHz on fewer than 10 % of occasions in the 64–66° band `[measured]`. **F:** much lower occurrence at 60° N than at auroral sites `[measured]`.
- **No distribution of decorrelation time or Doppler spread from auroral LEO data was found.** The worst cells below rest on the 1972 pass ([PF §2.5][pf-25]).

### Equatorial post-sunset

Within about 20° of the magnetic equator, activity begins after sunset, lasts from half an hour to hours and occurs on nearly every evening at solar maximum `[standard]`. VHF is usually saturated when scintillation is present, whatever the phase of the cycle `[measured; GEO, 137 MHz]` ([PF §2.7][pf-27]).

| Set C, one-way LEO | 137.67 MHz, Kwajalein 1979 | 137.67 MHz, Ancon 1977 | 413.02 MHz, Kwajalein 1979 | 413.02 MHz, Ancon 1977 |
|---|---|---|---|---|
| Samples with τ0 under 0.256 s | 58.9 % | 26.3 % | 17.4 % | 3.4 % |
| Samples with τ0 over 4.5 s | 17.5 % | 4.9 % | 44.8 % | 34.1 % |
| One-sigma Doppler width, 95th percentile | 4.90 Hz | 2.74 Hz | 1.58 Hz | 0.74 Hz |
| One-sigma Doppler width, 99th percentile | 7.46 Hz | 4.66 Hz | 2.14 Hz | 1.38 Hz |

`[measured]` ([PF §2.5][pf-25]). The smallest τ0, 24 ms (9.38 Hz), is the same at every frequency in both sets, which suggests a processing floor `[review inference]`. The Kwajalein passes were chosen as the most severe, at daily sunspot numbers of 135–218, and the two sets differ in site as well as in cycle phase.

Set D, a two-way path, gave coherence times of 0.36 s at 158 MHz and 0.77 s at 422 MHz at a two-way S4 of 1, and below 0.1 s in the strongest cases. Its coherence bandwidth never fell under 0.7 MHz, so the fading is flat across an SSB passband `[measured; 5 passes]`. A one-way link would show longer coherence times, by a factor the review could not state `[review inference]`.

### Frequency and the solar cycle

- **Scaling.** In weak and moderate scintillation S4 falls as f^-1.5 `[standard]`: 436 MHz sees 0.19 of the S4 at 146 MHz. In strong scatter both bands saturate, while coherence time still lengthens about as f^0.9 `[measured; D]` ([PF §2.4][pf-24]).
- **Solar cycle.** Auroral phase scintillation rose with sunspot number (Poker Flat 1976 to 1979, Tromsø 1988 to 1989) `[measured; LEO, 137–138 MHz]`. Cycle 25 peaked in October 2024 according to the [SILSO][src-silso] page read on 17 December 2026 `[documentation]`. **No VHF or UHF scintillation measurement from 2024–2026 was found.** The review infers that the solar-maximum sets (1979–1981, 1989) overstate a typical evening in 2027–2029 and the solar-minimum sets understate it `[review inference]` ([PF §2.7][pf-27]).
- **Absorption** is minor: at most 2.2 dB at 145.9 MHz at 5° elevation in auroral conditions `[derived from standard]` ([PF §2.8][pf-28]).

### Summary by regime and band

Ionospheric contribution only. The review warns that "not measured" cells and review-inference entries are not design numbers ([PF §9][pf-9]).

| 145.8–146 MHz | Fade depth | Decorrelation time | Doppler spread, one sigma | Behind the row |
|---|---|---|---|---|
| Quiet mid-latitude, moderate | under 1 dB | seconds or more | under 0.1 Hz | Depth `[standard, derived]` from H. Time and spread `[review inference]`; not measured |
| severe | 3 dB (1 % of time) | same | same | as above |
| worst | 12 dB (0.1 % of time) | not known | not known | as above |
| Disturbed mid-latitude, moderate | 6–12 dB p-p (S4 0.3–0.5) | 0.5–1 s | 0.2–0.5 Hz | Time `[measured; A, few passes]`. No source stated for the depth |
| severe | 21 dB p-p (S4 0.8) | about 0.1–0.3 s | 1–2 Hz | `[review inference]`, an interpolation |
| worst | Rayleigh, 40 dB p-p | at most 60–90 ms | at least 2.6–3.5 Hz | `[measured; A, one pass]`; time and spread `[derived]` bounds |
| Auroral, moderate | S4 0.15–0.25, 2–5 dB p-p | about 1 s | 0.2 Hz | S4 `[measured; B, 1,043 passes]`. Time and spread `[review inference]` from A |
| severe | S4 0.4–0.5 as a night-time mean, 9–12 dB p-p; S4 above 0.3 for 55–68 % of the night | not measured | not measured | `[measured; B]` |
| worst | Rayleigh, 40 dB p-p | at most 60–90 ms | at least 2.6–3.5 Hz | `[measured; A, one pass]` |
| Equatorial post-sunset, moderate | above 20 dB p-p in most events | τ0 under 0.256 s on 26 % of samples | 2.7 Hz (95th percentile, 1977) | `[measured; C]`. Saturation `[measured; GEO]` |
| severe | same | on 59 % of samples | 4.9 Hz (95th percentile, 1979) | `[measured; C, 11 selected passes]` |
| worst | same | 24 ms | 7.5 Hz (99th percentile) to 9.4 Hz (largest) | `[measured; C]`; floor suspected |

| 435–438 MHz | Fade depth | Decorrelation time | Doppler spread, one sigma | Behind the row |
|---|---|---|---|---|
| Quiet mid-latitude, moderate / severe / worst | under 0.2 dB / 0.3 dB (1 %) / 1.3 dB (0.1 %) | not limited by the ionosphere | under 0.1 Hz | as at 146 MHz |
| Disturbed mid-latitude, moderate | 1–2 dB p-p (S4 0.06–0.1) | about 0.5 s | 0.3–0.5 Hz | Depth `[derived]`, scaled by f^-1.5. Time `[measured; A]` |
| severe | not measured | not measured | not measured | — |
| worst | Rayleigh, 45 dB p-p | at most 100–110 ms | at least 2.0–2.2 Hz | `[measured; A, one pass]`; time and spread `[derived]` bounds |
| Auroral, moderate | S4 0.03–0.05 | about 1 s or more | under 0.2 Hz | `[derived]`, scaled from B |
| severe | S4 0.08–0.1 | not measured | not measured | `[derived]`, scaled from B |
| worst | Rayleigh, 45 dB p-p | at most 100–110 ms | at least 2.0–2.2 Hz | `[measured; A, one pass]` |
| Equatorial post-sunset, moderate | patchy, moderate S4 | τ0 under 0.256 s on 3 % of samples | 0.7 Hz (95th percentile, 1977) | `[measured; C]` |
| severe | frequent strong fading, estimated at about 20 dB | on 17 % of samples | 1.6 Hz (95th percentile, 1979) | `[measured; C]`. Depth `[operator report]`: one mailing-list thread from Taiwan, May 2019, attribution not verified |
| worst | Rayleigh-like at the anomaly crests, either side of the magnetic equator, at solar maximum | 24 ms | 2.1 Hz (99th percentile) to 9.4 Hz (largest) | `[measured; C]`. Amplitude inferred from GEO data at 257 MHz |

In the moderate rows of the mid-latitude and auroral regimes the scattering is weak: time and spread describe the small fluctuating part of the signal, and most of the power stays coherent `[review inference]`. The review counts the equatorial time and spread cells and the two worst-case depths from the 1972 pass as the best supported.

## What the figures mean for tones, windows and spacing

The modem's terms `[documentation]` ([RC §1][rc-1]; [RC §4][rc-4]): one-cell tones last 160, 64, 32 and 16 ms at tone rates of 6.25, 15.625, 31.25 and 62.5 per second, and longer holds exist. Tone spacing must be at least twice the declared Doppler width, and a tone at least four times the differential delay ([guide][guide-spread]). The receiver scores per-tone energy and coherent windows of several lengths as two branches on the same block, and a deep fade can leave little energy for either ([specification][spec-proj]).

### Tones and coherent windows

- **1972 pass.** τ0 was at most 64–87 ms at 150 MHz and 102–113 ms at 400 MHz ([script §14a][pf-out]). Tones of 16 and 32 ms are shorter than both bounds, 64 ms is comparable with the 150 MHz bound, and 160 ms exceeds both (*derived here*).
- **Set C.** τ0 was under 256 ms on 59 % and 26 % of samples at 137.67 MHz and on 17 % and 3 % at 413 MHz. The share under 160 ms is not tabulated.
- **Across tones.** Where τ0 is shorter than the tone, a longer coherent window gains nothing; per-tone energy is then the branch that still collects the signal. In weak scatter most of the power stays coherent and a long window loses little. On a quiet path the ionosphere does not limit the window, but a 0.2–0.5 Hz line from an AO-73-class tumble caps it at about 2–5 s `[review inference]` ([PF §2.5][pf-25]; [§4.3][pf-43]; [§9][pf-9]).
- **Amplitude.** In Rayleigh fading the signal is more than 10 dB below its mean for 9.5 % of the time and more than 20 dB below for 1.0 %. At an S4 of 0.5 the 10 dB figure is 0.08 % `[derived; Nakagami model]` ([PF §2.6][pf-26]). A 5–13 s word spans many independent fades in strong scintillation, which favours coding and penalises anything that needs a steady amplitude `[review inference]`.

### The spacing rule depends on what "width" means

The rule allows a declared width of half the spacing: 3.125, 7.81, 15.6 and 31.25 Hz at 6.25, 15.625, 31.25 and 62.5 Hz `[derived]` ([script §9][pf-out]). PF found that the verdict depended on whether width meant one sigma or two, and asked for the definition to be fixed ([PF §2.5][pf-25]). RC supplies it: a Gaussian declaration is the full two-sigma width `[documentation]` ([RC §4][rc-4]). The two-sigma column below is therefore the modem's own reading. The last column shows what the other reading would allow.

| Case | One-sigma width | Two-sigma width | Smallest eligible spacing, two-sigma reading | One-sigma reading |
|---|---|---|---|---|
| Quiet mid-latitude, either band | under 0.1 Hz | under 0.2 Hz | 6.25 Hz | 6.25 Hz |
| Weak scatter (moderate rows) | 0.2–0.5 Hz | 0.4–1.0 Hz | 6.25 Hz | 6.25 Hz |
| 1972 pass, 400 MHz | at least 2.0–2.2 Hz | at least 4.1–4.3 Hz | 15.625 Hz or wider | 6.25 Hz or wider |
| 1972 pass, 150 MHz | at least 2.6–3.5 Hz | at least 5.2–6.9 Hz | 15.625 Hz or wider | 6.25 or 15.625 Hz, or wider |
| Set C, 413 MHz, 1977, 95th percentile | 0.74 Hz | 1.5 Hz | 6.25 Hz | 6.25 Hz |
| Set C, 413 MHz, 1979, 95th / 99th | 1.58 / 2.14 Hz | 3.2 / 4.3 Hz | 15.625 Hz (3.16 against 3.125 Hz at the 95th) | 6.25 Hz |
| Set C, 137.67 MHz, 1977, 95th / 99th | 2.74 / 4.66 Hz | 5.5 / 9.3 Hz | 15.625 / 31.25 Hz | 6.25 / 15.625 Hz |
| Set C, 137.67 MHz, 1979, 95th / 99th | 4.90 / 7.46 Hz | 9.8 / 14.9 Hz | 31.25 Hz | 15.625 Hz |
| Set C, largest (the 24 ms floor) | 9.38 Hz | 18.8 Hz | 62.5 Hz | 31.25 Hz |

The two-sigma widths and the spacings are *derived here*: twice the one-sigma value, compared with the limits above. They agree with PF's statements that on the two-sigma reading 6.25 Hz spacing fails on about 5 % of the 1979 samples at 413 MHz and 15.625 Hz spacing on more than 5 % at VHF. The percentages hold only for nights of the kind set C selected, and the 1972 widths are lower bounds. In the guide's table for this rule the 160 ms one-cell tone belongs to the 6.25 Hz spacing alone, so each case that excludes that spacing also moves those profiles to tones of 64 ms or shorter `[documentation]` ([guide][guide-spread]).

### No existing declaration fits a disturbed satellite path

The Doppler / delay list has thirteen entries, written here as (width, excess delay). They run from None (0 Hz, 0 ms) to Aurora worst (55 Hz, 11 ms). None is for a satellite or line-of-sight path, and the VHF and UHF presets use HF best (0.1 Hz, 0.5 ms) `[documentation]` ([RC §4][rc-4]). Matching each two-sigma width to the smallest entry at or above it (*derived here*):

- **Under 0.2 Hz** (quiet; inferred, not measured): HF typical (0.5 Hz, 1 ms). HF best is narrower than the review's upper bound.
- **0.4–1.0 Hz** (weak scatter): HF common (1 Hz, 2 ms).
- **1.5–6 Hz** (the 1972 pass at 400 MHz as a lower bound; set C at 413 MHz; set C at 137.67 MHz, 1977, 95th percentile): EME focused (6 Hz, 0.5 ms), the only entry between 1 and 10 Hz.
- **6–10 Hz** (the 1972 pass at 150 MHz, whose lower bound is 5.2–6.9 Hz; set C at 137.67 MHz, 1979, 95th percentile and 1977, 99th): HF moderate (10 Hz, 6 ms) or Aurora best (10 Hz, 3 ms).
- **14.9–18.8 Hz** (set C at 137.67 MHz, 1979, 99th percentile to the largest): HF worst (30 Hz, 7 ms).

Two misfits remain:

- **Delay.** The reviews' only delay figures are an ionospheric group delay of about 10 µs at 146 MHz `[derived from standard]` ([PF §3.5][pf-35]) and set D's 0.7 MHz coherence bandwidth. The entries at 10 Hz and above declare 3–11 ms. Under the four-times rule, 6 and 7 ms exclude a 16 ms tone (*derived here*: 24 and 28 ms needed).
- **Effects outside the declaration.** Nulls lasting seconds to minutes, impulsive noise and a slow common shift are not Doppler spread. The guide says the declarations do not describe outages, interference or slow motion of the carrier centre `[documentation]` ([guide][guide-spread]).

## Faraday rotation is a 2 m problem for linear antennas

Rotation falls as f^-2: 435.6 MHz sees 0.11 of the rotation at 145.9 MHz `[standard]` ([PF §3.1][pf-31]). With linear antennas at both ends, each half turn of change is a null.

| Vertical content | 145.9 MHz: turns overhead / largest in pass | Nulls per pass | Shortest null spacing | 435.6 MHz: turns overhead / largest | Nulls per pass |
|---|---|---|---|---|---|
| 5 TECU | 0.36 / 0.82 | 1.4 | 506 s | 0.04 / 0.09 | 0.2 |
| 20 TECU | 1.44 / 3.28 | 5.8 | 127 s | 0.16 / 0.37 | 0.6 |
| 50 TECU | 3.59 / 8.20 | 14.4 | 51 s | 0.40 / 0.92 | 1.6 |
| 100 TECU | 7.19 / 16.4 | 28.8 | 25 s | 0.81 / 1.84 | 3.2 |

`[derived]`, an upper bound: 1,340 km satellite, 50° magnetic latitude, overhead pass in the magnetic meridian above 5°, all content in a 350 km shell ([PF §3.2][pf-32]; [script §3][pf-out]). At 800 km the spacings shorten to 361–18 s. At 15° magnetic latitude the counts are 2.1–41.5 at 145.9 MHz and 0.2–4.7 at 435.6 MHz. The content values are illustrative; none was sourced for a given day.

- **Observations**, by one author ([GM4IHJ][src-gm4ihj], 1994–2000): about 3–6 fades per pass at 145 MHz, one or two at 435 MHz, none noticed at 1,269 MHz, and a long deep fade about every two minutes at VHF `[operator report]` ([PF §3.3][pf-33]). They match the table for 5–20 TECU. His 29 MHz counts are five times his 145 MHz counts where the f^-2 law predicts about 25 times, and the sources do not resolve it.
- **Circular polarisation at either end** removes the nulls and leaves a shift of 0.02 Hz or less `[derived]`, with a fixed 3 dB between circular and linear. Omni "circular" antennas are nearly linear at the horizon, where rotation is largest, so nulls return on low passes `[review inference]` ([PF §3.4][pf-34]).
- **Source disagreement.** One AMSAT Journal article puts the loss between opposite circular senses at about 3 dB. GM4IHJ calls it large, and theory gives 3 dB for circular against linear and, ideally, complete rejection between opposite senses. PF assigns the 3 dB to the circular-to-linear case `[operator reports in conflict; review inference]` ([PF §6][pf-6]). LB likewise allows "far more" than 3 dB for a cross-polarised pair ([LB §3.1][lb-31]). The point matters on AO-7, whose turnstile swaps circular sense between the two hemispheres of its pattern `[documentation]`.

## Satellite rotation spans three orders of magnitude, and RS-44's period is not known

| Satellite | Attitude and antennas | Rotation found | Null spacing, linear to linear | Spectral line |
|---|---|---|---|---|
| AO-7 | A magnet locks one axis to the field and painted blades spin the body; canted turnstile (circular), dipole on 29.5 MHz | 14.6 min in 1974, 16 min on average, about 20.1 min in 2023 (telemetry) | about 10 min | 0.0008 Hz |
| FO-29 | Sun and geomagnetic sensors, magnetorquer, spin about the symmetry axis; antennas not stated | 10.7 s and 16.3 s from two telemetry decoders, June 1999 `[measured; one newsletter]`; nothing later | 5–8 s | 0.06–0.09 Hz |
| RS-44 | Still attached to its upper stage; 435 MHz antenna on top, 145 MHz below; type and polarisation not documented | **No period found.** AMSAT (27 April 2025): strong signals with short, deep fades | not known | not known |
| AO-73 | Magnet and two hysteresis rods; one deployable dipole per band | 2–5 s per turn (November 2022); about 30 rpm (December 2023) (telemetry) | 1–2.5 s | 0.2–0.5 Hz |

Attitude, antennas and periods `[documentation]` unless marked; spacings and lines `[derived]` ([PF §4.1][pf-41]; [LT §3][lt-3]; [AMSAT RS-44 page][src-rs44]). JO-97's spin is not documented. TO-108 and HO-113 are three-axis stabilised by design `[documentation]`. Where the reviews differ, LT supplies AO-73's dipoles and FO-29's 800 × 1320 km orbit, which PF could not confirm, and PF supplies AO-7's stabilisation from [King et al. 2024][src-king]. Oscillators and beacons are in [note 30][n30].

- **Depth.** No measured depth of rotation fades was found for any satellite. LB allows 10–20 dB for seconds at a time as a planning bound that no source measured `[review inference]` ([LB §3.1][lb-31]). A circular ground antenna removes the polarisation part of the fading but not the pattern part `[operator report]`.
- **Against a 5–13 s word:** AO-7 is static; FO-29 at its 1999 rate puts one or two nulls in each word; an AO-73-class tumble puts several, each long against a 16–160 ms tone `[review inference]` ([PF §4.2][pf-42]).
- **Frequency.** Every documented case stays under 0.7 Hz. For RS-44 an assumed 2 m lever arm gives 0.1 and 0.3 Hz at 145.9 and 435.6 MHz for a 60 s period, and 0.6 and 1.8 Hz for 10 s `[derived from assumptions; not a measurement]` ([PF §4.3][pf-43]).

## Ground reflections, blockage and low elevation at a fixed omni antenna

An antenna at height h over flat reflecting ground has 2h/λ lobes between horizon and zenith.

| Height | 145.9 MHz: lobes; first null | Fade period at 10° (800 / 1,340 km overhead pass) | 435.6 MHz: lobes; first null | Fade period at 10° |
|---|---|---|---|---|
| 2 m | 1.9; 30.9° | 342 / 421 s | 5.8; 9.9° | 115 / 141 s |
| 5 m | 4.9; 11.9° | 137 / 169 s | 14.5; 3.9° | 46 / 56 s |
| 10 m | 9.7; 5.9° | 68 / 84 s | 29.1; 2.0° | 23 / 28 s |

`[derived]`, with a reflection coefficient of −1 ([PF §5.1][pf-51]). One operator's rule of about ten fades from horizon to overhead for a 10 m mast agrees `[operator report; 1998]`.

- **Depth** was not found as a measurement at either band. Lobing is strongest at low elevation, over smooth ground or water, with antennas that are linear and horizontal near the horizon `[review inference]`.
- **Frequency content** is under 0.1 Hz. Scatterers within tens of metres stay below 0.5 Hz; only large reflectors hundreds of metres away reach several hertz, normally at small amplitude `[derived; review inference]` ([PF §5.2][pf-52]). A fixed station has no vehicle Doppler.
- **Models.** The ITU-R land-mobile-satellite models rest on measurements from 870 MHz to 20 GHz and are validated at neither band `[standard]` ([P.681-11][src-p681]). Woodland attenuation has ceilings of 11 dB at 145.9 MHz and 18 dB at 435.6 MHz on terrestrial paths `[derived from standard]` ([P.833-10][src-p833]).
- **Troposphere.** Multipath fading can be severe below about 4° inland and 5° over water, and the tropospheric scintillation method starts at 4 GHz `[standard]` ([P.618-14][src-p618]). Set A discarded its data below 2° as contaminated by the troposphere and surface multipath `[measured]`.
- **Blockage** is site-specific; no statistics for fixed stations were found ([PF §5.3][pf-53]).

## The antenna pattern adds to a 10–14 dB path-loss swing

| Satellite height | Extra free-space loss over zenith at 0° / 10° / 30° / 45° | Overhead pass above 0° / above 10° |
|---|---|---|
| 500 km | 14.2 / 10.6 / 5.2 / 2.7 dB | 11.5 / 7.4 min |
| 800 km | 12.3 / 9.4 / 4.8 / 2.6 dB | 15.3 / 10.6 min |
| 1,340 km | 10.2 / 8.0 / 4.3 / 2.3 dB | 21.4 / 15.9 min |
| 1,450 km | 9.9 / 7.8 / 4.2 / 2.3 dB | 22.6 / 17.0 min |

`[derived]`, independent of frequency ([PF §1.1][pf-11]). Of the time an overhead pass spends above 10°, 63–71 % is below 45° `[derived]`.

- A turnstile over a reflector favours 55–90° and an eggbeater 30–55°, with linear horizontal polarisation at the horizon `[modelled]`. On three 435–437 MHz downlinks an uncalibrated S-meter rose from S0–S2 at 0–10° to S7–S9 at 60–90° `[operator report]` ([ON6WG][src-on6wg]).
- No fixed antenna covers the sky uniformly at every height; a modified Lindenblad is best from about 10° to 50° `[modelled; 300 MHz]` ([Cebik 2006][src-cebik]).
- PF's reading: a zenith-favouring omni loses gain towards the horizon exactly where path loss is 8–11 dB higher, polarisation is linear and lobing is deepest. A low-angle omni flattens the level at the cost of deeper lobing and more terrestrial noise `[review inference]` ([PF §6][pf-6]).
- Neither PF nor LB obtained a measured gain pattern for an amateur satellite omni. LB assumes 0 dBic averaged over a pass ([LB §2.3][lb-23]).

## Noise at 2 m is set by the site and is impulsive; 70 cm is quiet on the ground

Median man-made noise, in decibels above thermal:

| Environment | 145.9 MHz, model | Measured at 137.5 MHz, 1999 | Measured 2009, interpolated to 145.9 MHz | 435.6 MHz, model |
|---|---|---|---|---|
| Business | 16.9 | 17.5 | 23 | 7.5 |
| Residential | 12.6 | 3.6 | 14 | 3.5 |
| Rural | 7.3 | — | — | −2.4 |
| Galactic | 2.2 | — | — | −8.7 |

Models `[modelled]`; measurements `[measured; two campaigns, two residential and two business sites each, Boulder and Denver]`; interpolation `[derived]` ([PF §7.1][pf-71]; [NTIA TR-02-390][src-ntia02]; [NTIA TR-11-478][src-ntia11]).

- **Range at 2 m:** about 4 dB (quiet residential, 1999), 13–14 dB (model; 2009 "residential" sites near businesses, roads or broadcast transmitters) and 17–23 dB (business) `[review inference]`, or −162, −152 and −143 dBm in a 6.25 Hz bin `[derived]`. The spread of nearly 20 dB exceeds every propagation term here except strong scintillation.
- **The surveys disagree with the model in both directions:** residential 3.6 dB measured against 13.2 dB modelled in 1999; business 28.1 dB against 20.0 dB at 112.5 MHz in 2009 `[measured]`.
- **Impulsive.** Impulsive components were present in every 137.5 and 402.5 MHz record, and mains-related impulses in 2009 `[measured]`. A demodulator that assumes Gaussian noise will be optimistic at 2 m in built-up areas `[review inference]`.
- **70 cm.** Medians lay within one standard deviation of receiver noise in 1999 and at most 0.5 dB above a 6.0 dB receiver in 2009 `[measured]`.
- **Model constants.** PF's are second-hand through an NTIA report. LB's are recalled from memory and extrapolated to 435 MHz, where they give 3.7, −0.6 and −5.9 dB for business, residential and rural sites, 3.5–4.1 dB below PF's (*derived here* by subtraction). Neither review opened Recommendation ITU-R P.372 ([LB §2.3][lb-23]; [note 50][n50]).

### Interference

- **In orbit at 435–438 MHz.** One CubeSat (LUME-1, 510 km) recorded 300 five-second spectra near 435 MHz in 2020–2021 and 170 near 437.28 MHz in 2022–2023, in relative power only. The strongest fifth of samples over northern Europe stood 6–7 dB above those further south, and about a fifth over parts of North America exceeded the ocean median by 5 dB. The interference is pulsed and radar-like, and most records were stationary for under 7 ms `[measured; one satellite]` ([PF §7.2][pf-72]; [Quintana-Diaz et al. 2021][src-lume1]; [2023][src-lume2]). The authors point to ground radars in the 420–450 MHz radiolocation allocation.
- **Exposure.** A 145.9 MHz uplink does not see this. AO-73, JO-97 and TO-108 take uplinks at 435.1–435.3 MHz and are exposed; AO-7 Mode B's uplink at 432.1 MHz lies outside the measured segments `[documentation]` ([LT §2][lt-2]).
- **Terrestrial signals through uplinks:** repeater outputs in 145.8–146.0 MHz in Italy and land stations in Thailand (2013), and a digital-voice hotspot on 435.35 MHz in the United States (2018) `[operator reports; no levels]`. A linear transponder retransmits them and gives them a share of its power.
- **Not found:** an in-orbit measurement of the 145.8–146 MHz uplink band; absolute levels at 435–438 MHz; evidence either way on 433.92 MHz devices, for which the search was not run; radar parameters; a measured amateur-station noise floor at 2 m.

## Small Doppler terms that no orbit prediction contains

A changing electron content shifts the carrier by 1.345·10^-7/f times its rate of change `[derived from standard]`. The term goes as 1/f, opposite to geometric Doppler. It flattens the predicted curve, changes sign near closest approach and varies over minutes, so it is an offset and not a spread ([PF §3.5][pf-35]; [DK §8][dk-8]).

| Largest value in an overhead pass | 145.9 MHz | 435.6 MHz |
|---|---|---|
| Smooth ionosphere, 5 / 20 / 50 / 100 TECU, 1,340 km satellite | 0.24 / 0.96 / 2.4 / 4.8 Hz | 0.08 / 0.32 / 0.80 / 1.6 Hz |
| Same, 800 km | 0.34 / 1.3 / 3.4 / 6.7 Hz | 0.11 / 0.45 / 1.1 / 2.2 Hz |
| Same, 500 km | 0.48 / 1.9 / 4.8 / 9.6 Hz | 0.16 / 0.64 / 1.6 / 3.2 Hz |
| Gradient of 1 TECU crossed in 10 s; 10 TECU in 60 s; 10 TECU in 10 s | 0.9; 1.5; 9 Hz | 0.3; 0.5; 3 Hz |
| Troposphere at 10° / 5° / 2° elevation | 0.05 / 0.13 / 0.24 Hz | 0.15 / 0.38 / 0.71 Hz |

All `[derived]`. The gradients are illustrative, and the tropospheric row (DK, at 435 MHz) assumes a 2.3 m zenith delay. DK's own cases are tabulated in [note 10][n10] and agree with PF at 100 TECU and 800 km; DK adds rates of change of 0.007–0.072 Hz/s at 145.9 MHz for 10–100 TECU `[derived]`. Both reviews place all the content below the satellite, which DK notes overstates the 400–600 km cases. DK used the superseded P.531-14.

- **No measured ionospheric Doppler in hertz at 145 or 435 MHz on a LEO pass was found** ([DK, limits][dk-lim]). The tropospheric term has one Transit pass, read from a figure `[measured; one pass]` ([DK §8][dk-8]). Neither term is in the [theoretical kinematics][calc].
- **In the modem.** A common shift from propagation has no declaration. The receiver tries three whole-word hypotheses, at 0 and ±0.390625 Hz, on disciplined long holds only `[documentation]` ([RC §4][rc-4b]).
- **Beacon scaling.** A shift measured on a 435.6 MHz beacon and scaled by the frequency ratio to a 145.9 MHz uplink is right for geometry and wrong for the ionosphere. The error is 0.21, 0.85, 2.1 and 4.3 Hz for 5, 20, 50 and 100 TECU at 1,340 km `[derived]` ([script §14i][pf-out]). DK's "0.7–7 Hz" for the same case is the whole uplink term at 800 km, a different quantity. In a loop through an inverting 145.9/435.6 MHz transponder the two legs partly cancel to 0.16–3.2 Hz `[derived]`. [Note 70][n70] weighs the routes.

## Compound worst cases the evidence supports

Each is a combination of findings labelled above, not a new measurement. Combined budgets are in [note 80][n80].

1. **A low poleward pass during a storm.** The path crosses the ionosphere 1,200–1,600 km poleward `[derived]`, inside a scintillation region that has moved to about 55° `[measured; second-hand]`. Fading is Rayleigh on both bands with τ0 of at most 60–110 ms `[measured; one pass, 1972]`, and auroral phase scintillation rose with sunspot number `[measured]`. This happens at the elevation where path loss is 8–11 dB above zenith `[derived]`, a zenith-favouring omni has least gain and linear polarisation `[modelled]`, ground lobing is deepest `[derived]` and Faraday nulls return `[review inference]`.
2. **An equatorial evening at solar maximum.** Saturated VHF fading on most evenings `[standard; measured, GEO]`, two-sigma widths of 9.8–14.9 Hz at 137.67 MHz on selected passes `[measured; doubled here]`, about 21–42 Faraday nulls per pass at 50–100 TECU `[derived]`, and content gradients that could add hertz of unpredicted shift `[derived; illustrative]`.
3. **A quiet ionosphere, a fast-tumbling satellite and a low pass.** Nulls every 1–2.5 s from an AO-73-class tumble `[derived]`, a coherent window capped at 2–5 s `[review inference]` and lobing fades of tens of seconds `[derived]`. Every 5–13 s word then contains several nulls with no ionospheric disturbance at all.
4. **2 m reception at a business site.** A floor up to about 20 dB above a quiet residential one, and impulsive `[measured]`, on the 145 MHz downlinks of AO-7 Mode B, AO-73, JO-97 and TO-108 `[documentation]`.
5. **A 70 cm uplink over Europe or North America.** Pulsed interference several decibels above the ocean floor at the satellite `[measured; one satellite]`, for the three transponders with uplinks at 435.1–435.3 MHz. AO-7's 432.1 MHz uplink lies outside the measured segments.

For a satellite with a 2 m uplink, such as RS-44, that uplink is the leg where weak-scatter S4 is about five times the 70 cm value `[derived]`, and a 70 cm beacon does not show it ([PF, implications][pf-imp]).

## What this note does not establish

- **Searches cut short.** PF completed about 26 searches before a shared budget ran out. Eight planned queries were not run: the full text of Rogers et al. 2009 (later fetched directly), NASA Reference Publication 1108 (Flock), the current ITU-R revisions (later confirmed directly), amateur reports of auroral flutter on satellite passes, the smoothed maximum of Solar Cycle 25, Fresnel-frequency formulae for LEO scans, aggregate 433 MHz short-range-device interference seen from orbit, and e-POP CER beacon results. A source not found is not evidence that none exists ([PF, limits][pf-lim]).
- **Named literature not opened:** Fremouw et al. 1978, Aarons 1982, Rino 1979, Kintner et al. 2007, Carrano and Groves, the WBMOD model documentation, CERTO/CIDR results, COSMIC-2 tri-band beacon papers (one FORMOSAT-7/COSMIC-2 receiver paper redirected to a login page), e-POP CER results, the text of Forte 2008, the longer Crane technical note, Subash and Cannon 2022, a 2023 paper using 400 MHz LEO beacon S4, Busch et al. 2015 on UWE-3, and current AMSAT-BB threads on RS-44 fading ([PF, not opened][pf-not]). DK did not open Guier and Weiffenbach 1960, Guier 1963 or Hopfield 1963, and did not search the DORIS literature ([DK, limits][dk-lim]).
- **Auroral LEO time scales.** No distribution of decorrelation time or Doppler spread; the worst cells rest on one pass from 1972 whose spectrum was not resolved.
- **Mid-latitude LEO occurrence.** No numbers at 150 or 400 MHz; the Lerwick set holds them only in plots, and the provenance of the P.618-14 table is not stated.
- **Solar Cycle 25.** No VHF or UHF scintillation measurement from 2024–2026; the smoothed maximum was not obtained.
- **One-way against two-way** coherence time, and set C's selection rule, sample count, estimator and 24 ms minimum.
- **A formula in P.531-16** relating the Nakagami coefficient to S4 evaluated wrongly as extracted. The script uses m = 1/S4², and the printed Recommendation should be checked.
- **Electron content.** No climatology for 2026–2030; the TECU cases are illustrative. Measured Faraday rotation on amateur links is one author's counts and one logged pass.
- **Satellite rotation.** No period, lever arm, antenna type or polarisation for RS-44; no FO-29 spin later than 1999; AO-7's present spin and the size of its supply-related frequency modulation; no measured fade depth for any satellite ([LT, limits][lt-lim]).
- **Ground multipath.** No measured null depths or fade statistics at 146 or 436 MHz for fixed omni antennas; no land-mobile-satellite model validated below 800 MHz; no blockage statistics; no tropospheric scintillation or low-angle fading measurement at these bands.
- **Omni patterns.** Cebik's numeric tables were not extracted; no gain-against-elevation data for quadrifilar helix antennas; the eggbeater figures come from one modelling article; an AMSAT Journal comparison of omni antennas (May/June 2020) was not available to LB.
- **Noise and interference.** Recommendation ITU-R P.372 was opened by neither review (the files of its September 2026 revision and the one before exceeded the fetch limit), and its quiet-rural curve was not verified; the measured data are from one metropolitan area in 1999 and 2009; the items under "Not found" above remain open.
- **The modem under these channels.** No source tested the modem against fading, Doppler spread or impulsive noise of these kinds, and the calculations in [`calc/`][calc] include neither fading nor noise. The comparison with spread declarations is arithmetic on declared widths only.
- **29 MHz and the bands above 1 GHz** are left to [PF §8][pf-8]. No LEO scintillation or Faraday measurement at 29 MHz was found beyond operator fade counts.

## Open questions

1. What are RS-44's rotation period and null depth today? Its beacon's amplitude record would show both, and no source has published them.
2. Which regime is the service meant to work in? The declared width follows from that choice. On the two-sigma reading the 6.25 Hz lattice passes only the quiet, weak-scatter and mildest equatorial 70 cm cases.
3. Would a declaration of several hertz with no excess delay be represented correctly by a simulator that separates its two rays by the declared delay ([guide][guide-spread])?
4. How wide was the 1972 spectrum, and do distributions of auroral LEO time scales exist in the unopened Wideband, HiLat or Polar BEAR literature?
5. Do any LEO beacon measurements at VHF or UHF exist from Solar Cycle 25?
6. What are the 2 m noise floor and its impulsive content at the stations that would use the service, and how do the modem's energy cutoffs behave under them?
7. How deep are rotation, Faraday and lobing nulls on real omni antennas at 146 and 436 MHz?
8. Is the ionospheric Doppler on a 2 m uplink large enough to matter at 6.25 Hz spacing, and are public electron-content maps accurate enough to remove it? PF did not examine the second point.

[pf]: reviews/review-propagation-fading-scintillation.md
[pf-out]: reviews/scripts/review-propagation-fading-scintillation-derived.out.txt
[pf-11]: reviews/review-propagation-fading-scintillation.md#11-path-loss-swing-and-pass-duration
[pf-12]: reviews/review-propagation-fading-scintillation.md#12-where-the-path-meets-the-ionosphere
[pf-13]: reviews/review-propagation-fading-scintillation.md#13-scan-speed-fresnel-scale-and-corner-frequency
[pf-21]: reviews/review-propagation-fading-scintillation.md#21-what-the-current-itu-r-texts-say
[pf-22]: reviews/review-propagation-fading-scintillation.md#22-measurements-on-leo-paths-at-vhf-and-uhf
[pf-23]: reviews/review-propagation-fading-scintillation.md#23-measurements-on-geostationary-and-quasi-stationary-paths-244257-mhz-15-ghz
[pf-24]: reviews/review-propagation-fading-scintillation.md#24-frequency-scaling-laws-and-limits
[pf-25]: reviews/review-propagation-fading-scintillation.md#25-coherence-time-and-doppler-spread-on-leo-paths
[pf-26]: reviews/review-propagation-fading-scintillation.md#26-amplitude-statistics
[pf-27]: reviews/review-propagation-fading-scintillation.md#27-regions-seasons-and-the-solar-cycle
[pf-28]: reviews/review-propagation-fading-scintillation.md#28-absorption
[pf-31]: reviews/review-propagation-fading-scintillation.md#31-faraday-rotation-standard-values
[pf-32]: reviews/review-propagation-fading-scintillation.md#32-faraday-rotation-through-a-leo-pass
[pf-33]: reviews/review-propagation-fading-scintillation.md#33-faraday-rotation-observations
[pf-34]: reviews/review-propagation-fading-scintillation.md#34-what-faraday-rotation-costs
[pf-35]: reviews/review-propagation-fading-scintillation.md#35-ionospheric-doppler
[pf-41]: reviews/review-propagation-fading-scintillation.md#41-what-is-documented-for-the-satellites-of-interest
[pf-42]: reviews/review-propagation-fading-scintillation.md#42-amplitude-effects-of-rotation
[pf-43]: reviews/review-propagation-fading-scintillation.md#43-phase-and-frequency-effects-of-rotation
[pf-51]: reviews/review-propagation-fading-scintillation.md#51-ground-reflection-lobing
[pf-52]: reviews/review-propagation-fading-scintillation.md#52-scatterers-off-the-path
[pf-53]: reviews/review-propagation-fading-scintillation.md#53-what-the-itu-r-models-cover
[pf-6]: reviews/review-propagation-fading-scintillation.md#6-omnidirectional-ground-antennas-and-the-path-loss-swing
[pf-71]: reviews/review-propagation-fading-scintillation.md#71-external-noise-on-the-ground
[pf-72]: reviews/review-propagation-fading-scintillation.md#72-interference-at-the-satellite-uplink-side
[pf-8]: reviews/review-propagation-fading-scintillation.md#8-29-mhz-ao-7-mode-a-downlink-and-the-higher-bands
[pf-9]: reviews/review-propagation-fading-scintillation.md#9-summary-table-by-regime
[pf-imp]: reviews/review-propagation-fading-scintillation.md#implications-for-the-four-compensation-routes
[pf-lim]: reviews/review-propagation-fading-scintillation.md#what-this-review-could-not-establish
[pf-not]: reviews/review-propagation-fading-scintillation.md#not-opened
[dk]: reviews/review-doppler-kinematics.md
[dk-8]: reviews/review-doppler-kinematics.md#8-atmospheric-contributions-to-the-doppler-itself
[dk-lim]: reviews/review-doppler-kinematics.md#what-this-review-could-not-establish
[lt]: reviews/review-linear-transponder-satellites.md
[lt-2]: reviews/review-linear-transponder-satellites.md#2-inventory-linear-transponders-in-orbit-and-not-known-to-be-dead
[lt-3]: reviews/review-linear-transponder-satellites.md#3-notes-on-each-satellite
[lt-lim]: reviews/review-linear-transponder-satellites.md#what-this-review-could-not-establish
[lb]: reviews/review-link-budget-and-operating-rules.md
[lb-23]: reviews/review-link-budget-and-operating-rules.md#23-ground-omni-antenna-and-receive-noise-temperature
[lb-31]: reviews/review-link-budget-and-operating-rules.md#31-downlink-by-satellite-class
[rc]: reviews/review-matrix-modem-repository-context.md
[rc-1]: reviews/review-matrix-modem-repository-context.md#1-waveform-facts
[rc-4]: reviews/review-matrix-modem-repository-context.md#the-doppler--delay-dropdown
[rc-4b]: reviews/review-matrix-modem-repository-context.md#six-quantities-the-documents-keep-apart
[guide-spread]: ../../../docs/matrix-modem.md#choose-a-waveform-from-the-declared-spread
[spec-proj]: ../../../_appraisal/matrixModem-FSK.md#projection-and-evidence
[calc]: calc/README.md
[n10]: 10-doppler-over-a-pass.md
[n30]: 30-satellites-and-transponders.md
[n50]: 50-link-budget-coexistence-and-rules.md
[n70]: 70-compensation-routes-against-the-evidence.md
[n80]: 80-situations-moderate-to-worst.md
[src-p531]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.531-16-202509-I!!PDF-E.pdf
[src-p618]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.618-14-202308-I!!PDF-E.pdf
[src-p681]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.681-11-201908-I!!PDF-E.pdf
[src-p833]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.833-10-202109-I!!PDF-E.pdf
[src-crane]: https://archive.ll.mit.edu/mission/aviation/publications/publication-files/ms-papers/Crane_1974_ASM_MS-3633_WW-20658.pdf
[src-fremouw]: https://archive.org/stream/DTIC_ADA110773/DTIC_ADA110773_djvu.txt
[src-mokole]: https://archive.org/stream/DTIC_ADA239534/DTIC_ADA239534_djvu.txt
[src-rogers]: https://eprints.lancs.ac.uk/id/eprint/67109/1/rds5638.pdf
[src-basu-hilat]: https://archive.org/stream/DTIC_ADA200761/DTIC_ADA200761_djvu.txt
[src-kersley]: https://archive.org/stream/DTIC_ADA222861/DTIC_ADA222861_djvu.txt
[src-basu-geo]: https://archive.org/stream/DTIC_ADA201770/DTIC_ADA201770_djvu.txt
[src-mrak]: https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2023.1091340/full
[src-silso]: https://www.sidc.be/SILSO/home
[src-king]: https://amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf
[src-rs44]: https://www.amsat.org/two-way-satellites/rs-44/
[src-gm4ihj]: https://www.amsat.org/amsat/ftp/articles/satgen/sgen257.txt
[src-on6wg]: https://qsl.net/k/kd7tww/Antennas/Antenne%20Eggbeater-Engl-Part1-Full.pdf
[src-cebik]: https://antenna2.github.io/cebik/content/vhf/fsat.html
[src-ntia02]: https://its.ntia.gov/publications/download/TR-02-390.pdf
[src-ntia11]: https://its.ntia.gov/publications/download/11-478.pdf
[src-lume1]: https://www.mdpi.com/2072-4292/13/16/3252
[src-lume2]: https://rogerbi.folk.ntnu.no/publ/2024_Acta_A_LUME-1_UHF-measurements.pdf

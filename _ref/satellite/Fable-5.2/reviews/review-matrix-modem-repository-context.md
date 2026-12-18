# Review: what the Matrix Modem repository already says about carrier offset, drift, Doppler, timing and the GUI

17 December 2026 · Scope: this repository only, read for everything that bears
on working through a satellite with a large, fast-changing Doppler shift. No
web research, no builds and no tests. Method: section-by-section reading of the
Matrix Modem guide and specification, the oscillator and algorithm research
notes and the planner, receiver and GUI source, with about 40 `grep` searches
(Doppler, drift, slew, offset, curved, chirp, satellite, EME, IC-7100, CI-V,
CAT, hamlib, rigctl, TLE, orbit, UTC, clock) across about 35 files. Line
numbers are those of the working tree on this date (HEAD `f1cdda2d`).

## How to read this note

Paths are relative to the repository root. Two files are cited so often that
they are abbreviated: **MM** is `docs/matrix-modem.md` and **SPEC** is
`_appraisal/matrixModem-FSK.md`.

| Label | Meaning here |
| --- | --- |
| `[documentation]` | Stated by a guide, the specification or the source code |
| `[measured]` | Reported by the repository as a result. Nearly all Matrix results are native replays of synthetic captures, marked "synthetic replay"; bench measurements of real radios are marked "bench" |
| `[derived]` | Arithmetic the repository itself shows |
| `[derived here]` | Arithmetic done in this note from repository values, shown in place |
| `[review inference]` | My reading across files |

## Summary

1. **The modem already separates the four quantities a satellite link mixes
   together.** The specification tells designers to treat absolute carrier
   uncertainty, long-term carrier motion, diffuse Doppler and sample-clock slip
   as different limits, and to keep the oscillator bound apart from a
   propagation-induced common shift (SPEC:17, :21). The **Doppler / delay**
   dropdown declares only diffuse width and excess delay.
2. **Carrier offset reach is set by the receive geometry, not by one number.**
   Ordinary search covers up to ±31.25 Hz; guarded coded MFSK up to ±593.75 Hz
   inside an SSB passband; the 8 kHz wide-offset profile ±1,650 Hz; the wide
   receive IF ±3,500 Hz; the 32 kHz wide EME front end ±9,500 Hz. Grid steps
   are 6.25 Hz or 31.25 Hz bins and half-bin chord endpoints.
3. **Drift is handled as an unshaped rate limit.** For an IC-7100 pair the
   Auto budget is 4 ppb/s, which is 0.58 Hz/s at 144 MHz and 1.8 Hz/s at
   450 MHz. The only demonstrated tens-of-Hz/s case is the coarse-tuned EME
   plan (77.33 Hz/s budget, a 70 Hz/s ramp recovered) on the 32 kHz capture.
4. **"Fixed Doppler" exists and is static.** It converts one constant radial
   velocity into an adjusted external RF dial value for the operator. It is
   explicitly not precompensation or tracking, and routine planning uses no
   drift trial.
5. **Bulk Doppler is delegated to the station everywhere it is mentioned.**
   EME text says to compensate lunar Doppler at the station; the Fast FM text
   says the radio has already tuned a satellite's common shift.
6. **Timing is generous.** The default UTC address search is six seconds
   either side, with a 2.048 s launch grid, a ±100 ppm sample-clock allowance
   and optional Clock sync, Region, Offset and Audio error declarations. UTC
   comes from the computer's system clock.
7. **The application has no radio control, no orbit or map code and no
   station-location input.** The guide says Matrix sends no tuning commands and
   names Hamlib only as what a future adapter could use.
8. **A satellite tab is described only in `FURTHER-agents.txt`**, which lists
   predictive fixed Doppler, beacon reception and a repeater "radar" echo as
   the three routes.
9. **Design rules that would bind a satellite mode** are explicit: the
   on-air format and UTC search are preserved by receiver-side changes,
   hypotheses belong inside a shared transform, automatic mode pursues the
   computational ceiling, modest uniform loss is preferred to a drastic
   failure, and all signal processing is native C++.

## 1. Waveform facts

| Profile | Sampling and analysis | Tone spacing | Tone rate and cell | Positions and span | One-copy ten-bit word | Where |
| --- | --- | --- | --- | --- | --- | --- |
| Reference 6.25 Hz lattice ("standard") | 3,200 complex samples/s from 48 kHz audio; 512-sample cell and FFT | 6.25 Hz | 6.25 tones/s; 160 ms cell; holds of 1–32 cells, 64 on the wide grid | 352 positions, 450–2,643.75 Hz, centre 1,550 Hz; guarded pool of 128 positions, 1,475–2,268.75 Hz | 32 tones, 5.120 s; 10.24 s with two copies | `include/datapump/matrix/modem.hpp:23–28`, `:38`, `:50–51`; MM:3697–3709; SPEC:35–57 `[documentation]` |
| Compact profiles | Not restated per profile in the sections read | 15.625, 31.25, 62.5 or 125 Hz | 15.625, 31.25 or 62.5 tones/s | Pools of 128, 64, 32 or 16 tones | 2.048 s, 1.024 s or 0.512 s | MM:3500–3510, :3528–3529 `[documentation]` |
| Coded MFSK | 8,000 complex samples/s; 128-sample (16 ms) looks on a 256-point FFT | 62.5 or 125 Hz | Selections of 16, 32, 64 or 160 ms (1, 2, 4 or 10 looks), then 320–2,560 ms | Centre 1,850 Hz; must fit 250–3,500 Hz audio and ±1,650 Hz IQ | Copies 1–256 chosen by the planner | MM:2198–2214, :2236–2238, :2339–2341, :2365–2368 `[documentation]` |
| Wide-offset SSB rolling | 8 kHz IQ, rolling FFT history | 15.625, 31.25, 62.5 or 125 Hz | Held tones | 32, 16, 8 or 4 positions | For example 98.304 s at 450 MHz | MM:2788–2793, :2798–2800, :2860–2862 `[documentation]` |
| Wide receive IF | 8 kHz complex centred on a 4,500 Hz real input; 1,000–8,000 Hz | Transmit tones unchanged, centred 1,850 Hz | — | — | — | MM:3396–3399; `modem.hpp:33–34` `[documentation]` |
| Wide EME IF | 32 kHz complex, 12 kHz centre, 2,500–21,500 Hz front end | 62.5 Hz | — | — | 16.384 s; 8.192 s for coarse tune | MM:4505–4512, :4554–4555; `include/datapump/matrix/link_plan.hpp:54–55` `[documentation]` |
| Sub9 | 2.56 complex samples/s; 20 cells per tone; 5 positions | — | — | — | — | `modem.hpp:40–48` `[documentation]` |

Other fixed properties:

- **One tone at a time, constant amplitude, with one keyed phase per tone**
  drawn from {0°, 90°, 180°, 270°} (SPEC:65–66) `[documentation]`.
- **1,024 word hypotheses in every profile** (`modem.hpp:50`; MM:3529)
  `[documentation]`.
- **Tone transitions** in coded MFSK are 1.5 ms smooth steps with a ±1,400 Hz
  edge (MM:2252–2262) `[documentation]`.
- **In-band hop (experimental, 6.25 Hz profile only).** Hops last 0.4 s with
  20 ms quiet and a 20 ms ramp at each edge, and the word takes 12.8 s
  (MM:3705–3707; `modem.hpp:52–55`) `[documentation]`.
- **RF hopping ("Matrix FHSS").** Dwell choices are 0.4, 1, 2, 4, 10, 20 and
  40 s (`modem.hpp:217`). A list holds 2–512 RF dial values up to 300 GHz
  (MM:445–448; `modem.hpp:205`, `:216`). Phase is random at each retune and
  coherent windows stay inside one RF setting (MM:492–504, :544–548). The
  program sends no tuning commands (MM:432–438) `[documentation]`.
- **Completion.** A message ends on scored physical quiet: one slot by default,
  two optionally (`include/datapump/matrix/receiver.hpp:26`, `:65–67`; MM:163).
  There are no length headers, and end of capture supplies no quiet evidence
  (MM:3710–3712; `_appraisal/matrixModem.md:89`, `:105`) `[documentation]`.
- **Planning rule.** Spacing must be at least twice the declared Doppler width
  and a tone at least four times the differential delay (MM:3512–3517)
  `[documentation]`.

## 2. Carrier frequency offset: what is searched today

### Declared offset by oscillator class

The planner multiplies a **pairwise** ppm allowance by the RF translation and
adds the audio clock's ppm times the audio frequency (MM:3055–3061).

| Class (Console label) | Pairwise offset | At 30 MHz | At 144 MHz | At 450 MHz | Where |
| --- | ---: | ---: | ---: | ---: | --- |
| Free-running crystal | 100 ppm | ±3,000 Hz | ±14,400 Hz | ±45,000 Hz | `src/tuning_presets.cpp:9`; MM:3392–3393 |
| CB SSB / ATS Mini V4 (±20 ppm per radio) | 40 ppm | ±1,200 Hz | ±5,760 Hz | ±18,000 Hz | `src/tuning_presets.cpp:11`; MM:2785–2786 |
| IC-7100 (±0.5 ppm per radio) | 1 ppm | ±30 Hz | ±144 Hz | ±450 Hz | `src/tuning_presets.cpp:14`; MM:3058–3059, :2862 |
| GPSDO XO / TCXO / OCXO, not verified | 0.5 / 0.2 / 0.1 ppm | ±15 / 6 / 3 Hz | ±72 / 28.8 / 14.4 Hz | ±225 / 90 / 45 Hz | `src/matrix/link_plan.cpp:128–130`, `:160`; MM:3038–3040 |
| GPSDO, Verified lock | 0.0001 ppm | ±0.003 Hz | ±0.014 Hz | ±0.045 Hz | `src/tuning_presets.cpp:17–19`; `link_plan.cpp:131`; MM:3067 |

The ppm values are `[documentation]`. The 30 MHz figures for the first three
rows are the guide's `[derived]`; the remaining hertz figures are
`[derived here]` as ppm × frequency. The guide's own 450 MHz example quotes
±450.28 Hz of coverage (MM:2862) and its 5.8 GHz examples ±5.8 kHz for two
±0.5 ppm radios and ±232 kHz for two ±20 ppm radios (MM:4502–4504). A GPSDO
shrinks the HF carrier range from ±30.26 Hz to ±0.27 Hz in the guide's
example (MM:1473–1485) `[derived]`.

### Reach and grid of each receive geometry

| Geometry | Offset reach | Grid step | Where |
| --- | --- | --- | --- |
| Reference lattice, ordinary search | Default radius 18.75 Hz; the ordinary route covers carriers within ±31.25 Hz with ±100 ppm clock | 6.25 Hz FFT bins; the specification proposes a coherent-window frequency step of 1/(2U) | `receiver.hpp:69`; `src/gui/matrix/screen.cpp:467`; MM:1653–1658; SPEC:473 |
| Disciplined long holds | Carrier within ±0.01 Hz and clock within ±0.0001 ppm; or, at 8 kHz with at least 6 Hz of spread, carrier up to a quarter of the spread and clock up to ±100 ppm | 8,192-point FFT; three common-Doppler planes at 0 and ±0.390625 Hz | `receiver.hpp:32–42`; MM:1571–1598, :1634–1640 |
| Coded MFSK, narrow | Coherent symbol sums only while carrier uncertainty is at most half a cycle over one symbol (for example ±2.15 Hz over 160 ms); adjacent ±31.25 Hz half-bins added above 15.625 Hz of combined uncertainty | 31.25 Hz | MM:2342–2353 |
| Guarded coded MFSK, moving window | Above a 31.25 Hz radius, or with a slew declared, each look covers the whole offset window: up to 19 bins a side, ±593.75 Hz. Beyond ±500 Hz, five more overlapping nine-bin windows | 31.25 Hz; the peak is reported in 31.25 Hz steps | MM:2355–2383; `receiver.hpp:81–85` |
| Wide-offset SSB rolling (8 kHz) | Tones and guards inside 250–3,500 Hz audio and ±1,650 Hz complex; replays reached ±1,193.6 Hz | Path endpoints on the half-FFT-bin grid | MM:2788–2800, :2889–2910; `modem.hpp:30–32` |
| Wide receive IF | ±3,500 Hz usable; receive dial 2,650 Hz below the transmit dial on USB; both carrier signs searched | Same 8 kHz FFT | MM:3396–3409; `modem.hpp:33–34`; `_ref/algorithms-matrixModem/fsk-long-duration.md:974–977` |
| Wide EME IF (32 kHz) | ±9,500 Hz IQ edge; fixtures recovered at ±5,750 Hz | 0.256 s acquisition grid | `modem.hpp:35–37`; MM:4505–4517 |
| Wide EME, coarse tune | External tuning must hold the signal within ±3.5 kHz. A simulated tuner steps 4 kHz with 0.128 s looks and acquired near −217 kHz and +200 kHz | 0.128 s checkpoint grid | MM:4554–4563, :4613–4628; `link_plan.hpp:15`; `include/datapump/matrix/session.hpp:89–91` |
| Sub9 | Carrier within 0.9 Hz | — | `receiver.hpp:47` |

All rows are `[documentation]`; the replay results in them are `[measured]`
(synthetic replay). A separately declared **Tuned RX error** lets the operator
state that external tuning keeps the residual within a bound, with presets of
±15, ±30 and ±100 Hz and a limit of 3,500 Hz
(`src/gui/matrix/controller.cpp:611–613`; `link_plan.cpp:92–94`; MM:4482–4494).
The help text requires that the residual hold "throughout reception"
(`src/gui/matrix/screen.cpp:438`) `[documentation]`.

A point that matters for any wider software search: a tone the radio's filter
has removed cannot be recovered by searching (SPEC:318–328). The fixed
250–3,500 Hz SSB passband is the hard limit for the narrow geometries, and the
wider ones need a radio and sound interface that pass the stated band
(MM:3401–3405, :4508–4509) `[documentation]`.

## 3. Drift, curvature and slew

### The rate allowances

Each cell is a percentage of the pairwise offset over an interval. The planner
turns it into one rate (`link_plan.hpp:80–85`; `link_plan.cpp:124–130`;
MM:3033–3040).

| Class | Steady room | Indoor (Auto for non-GPSDO) | Rapid thermal | Verified lock |
| --- | ---: | ---: | ---: | ---: |
| Free-running crystal | 1 % / 5 min = 3.3 ppb/s | 4 % / 5 min = 13.3 | 20 % / 5 min = 66.7 | — |
| CB SSB / ATS Mini V4 | 2 % / 5 min = 2.7 | 10 % / 5 min = 13.3 | 20 % / 5 min = 26.7 | — |
| IC-7100 | 30 % / 5 min = 1.0 | 24 % / 1 min = 4.0 | 100 % / 1 min = 16.7 | — |
| GPSDO XO | 3 % / 30 s = 0.5 | 30 % / 30 s = 5 | 100 % / 25 s = 20 | 0.1 |
| GPSDO TCXO | 6 % / 30 s = 0.4 | 60 % / 30 s = 4 | 100 % / 10 s = 20 | 0.05 |
| GPSDO OCXO | 6 % / 30 s = 0.2 | 60 % / 30 s = 2 | 100 % / 10 s = 10 | 0.01 |

Percentages and intervals are `[documentation]`. The guide confirms 4 ppb/s
for the IC-7100, 5, 4 and 2 ppb/s for the GPSDO classes indoors and the
verified-lock values (MM:3042, :3063, :3067–3068); the other ppb/s values are
`[derived here]`. Auto resolves to Verified lock for a GPSDO and to the indoor
column otherwise (MM:3016–3017; `link_plan.cpp:155–157`).

The IC-7100 Auto value rests on one comparable radio: an IC-705 keyed at 10 W
moved about 1.57 ppb/s over 30 s, doubled for two opposed ends, with margin
(MM:3042–3045) `[measured]` (bench, one unit). The specification figure of
±0.5 ppm is given by Icom at 430 MHz over 0–50 °C, and the guide calls its use
at other frequencies an engineering assumption (MM:3735–3737)
`[documentation]`.

In hertz per second for an IC-7100 pair `[derived here]`: 0.12 Hz/s at 30 MHz
(the guide quotes a 0.12004 Hz/s bound including the audio clock, MM:3134),
0.58 Hz/s at 144 MHz and 1.8 Hz/s at 450 MHz (the guide's "about 1.8 Hz/s",
MM:2863). The rapid column gives 2.4 and 7.5 Hz/s at 144 and 450 MHz.

A measured **Slew override** replaces the table. It accepts 0 to 1,000 Hz/s
(`receiver.hpp:44`; `link_plan.cpp:78–80`; MM:3081–3085), is a developer
control (`screen.cpp:451–453`), and cannot be combined with the legacy drift
trial or the daily experiment (`link_plan.cpp:81–82`). The guide adds that the
requested rate, offset, spread and bandwidth must still fit a supported
receive geometry (MM:3084–3085) `[documentation]`.

### How the search is structured

| Structure | What it assumes | Numbers | Cost stated | Where |
| --- | --- | --- | --- | --- |
| Constant-frequency trial bank (ordinary waveforms) | Carrier moves at most `S` Hz/s, any shape | Loss uses the smaller of the full offset bound and midpoint quantization plus `S·T/2` | Three against five carrier trials at a 15 Hz radius is the guide's CPU comparison | MM:3087–3091, :3573–3594; `link_plan.cpp:331–339` |
| Signed linear drift trials (legacy) | One linear rate, tried at −, 0, + | Residual is a quarter of the drift bound times the word, admitted up to half an analysis bin; planner input limited to 1 Hz/s and defaulting to 0 | Not used in routine setup | MM:1392–1395, :3676–3679; `link_plan.hpp:33`; `link_plan.cpp:74–75`; `receiver.hpp:105–108` |
| Chord (endpoint-pair) search on the guarded and rolling receivers | `S`-Lipschitz carrier, free to reverse inside a section | Departure from the chord at fraction `u` of the word is at most `2·S·T·u·(1−u)`, so at most `S·T/2` | Extra noise, tone overlap and the finite family are charged before margin; six-way threshold with the extra windows | MM:3093–3102, :2376–2377; `fsk-long-duration.md:913–929` |
| Whole-word zero-offset hypothesis | Carrier anywhere inside the absolute envelope | Planner takes the stronger of the chord and zero-offset responses | Shortened one example plan from 9.71 to 1.86 days | MM:3113–3123 |
| Curved (quadratic) path | Centre, slope and curvature | Up to 7,936 cells per tone; checkpoints of 8.192 or 16.384 s | About nine times the relative work; kept only for the historical daily experiment | MM:2930–2957; `modem.hpp:73–74` |
| Daily sinusoid and "Carrier trajectories" diagnostic | 24-hour sinusoid plus signed linear ramps | 128 sections, 460 trajectories | 1.26 dB charge; 20-times work allowance | MM:1782–1871, :3282–3297, :3320 |
| Radio restart | One carrier change at a tone boundary, independent centres each side | Screens from −1,139 to +1,140 Hz | Separate search branch | MM:3145–3218; `receiver.hpp:148–151` |
| FHSS frequency tracking | Predicts the next word's offset per dial from decoded spectra | Retry window of at least three bins, widened for Doppler, residuals and slew | Continuation retry only; no credit in the link budget | MM:2412–2436 |
| Sub9 transform across tone sums | Linear drift templates referenced to the block midpoint | Drift centres at ±1.94 and ±5.82 bins; joint corner loss 1.752 dB | Frequency and drift search cost about 1.6 dB in that simulation | `_ref/algorithms-matrixModem/fsk-search-validity.md:7–9`; SPEC:109 |

All `[documentation]`; costs are the repository's `[derived]` or synthetic
`[measured]` figures. The guide states that the rate-bounded search preserves
the on-air format and the UTC search (MM:3102), and that a PLL retune, an
unbounded phase jump or a time-varying common propagation offset each needs
its own allowance (MM:3109–3110). The research note on the chord bound warns
that a large `S·T` can make the bandwidth or the work prohibitive
(`fsk-long-duration.md:926–927`).

### Rates that have actually been exercised

| Rate | Context | Result | Where |
| ---: | --- | --- | --- |
| 0.00192 Hz/s peak | 30 MHz IC-7100, 1.86-day word, bound 0.12004 Hz/s | Recovered at −1 and −4 dB-Hz | MM:3120–3134 |
| 0 and 0.3 Hz/s | Guarded MFSK trials at the 144 and 450 MHz shifts with measured slew bounds, one seed | Covered alongside the Rapid thermal case | MM:2618–2631 |
| 0.18 Hz/s | Crystal with CB SSB test limit, 393.216 s word | Planner accepts 159.6 dB, rejects 159.7 dB | MM:3136–3141 |
| 0.025, 0.34 and 0.40 Hz/s peak | IC-7100, CB SSB and free-running crystal Auto plans at 30 MHz | Recovered, one replay each | MM:3222–3240 |
| About 1.8 Hz/s | 450 MHz IC-7100 rolling reference, 98.304 s word | 3.47 dB modelled margin | MM:2860–2863 |
| 11.6 Hz/s | 5.8 GHz, GPSDO OCXO indoors | Exceeds the legacy narrow rolling budget | MM:4426–4427 |
| 70 Hz/s ramp, 77.33 Hz/s budget | Wide EME coarse plan, 8.192 s word, 32 kHz capture | Ramp from −3,000 to about +1,590 Hz recovered with a fixed receiver correction | MM:4616–4634 |

All `[measured]` as synthetic replays or planner outputs; none is a field
result, and the guide says so for each.

For scale `[derived here]`: with the IC-7100 Auto rate, `S·T/2` is 0.15, 0.59,
1.5, 8.9 and 41 Hz at 144 MHz for words of 0.512, 2.048, 5.12, 30.72 and
143.36 s, and 0.46, 1.8, 4.6, 28 and 129 Hz at 450 MHz. The last two word
lengths are what the VHF and UHF presets select at 200 dB (MM:2563–2577).

`[review inference]` The chord bound is written for an arbitrary path with a
bounded rate. A predicted satellite curve is smooth, so after a chord (linear)
fit the departure depends on curvature, not on the rate. The repository has
both treatments (the unshaped bound and the quadratic search) but no statement
of which would apply to a known trajectory with a small unknown error.

## 4. How Doppler is declared, and the distinctions drawn

### The Doppler / delay dropdown

The Matrix list is the shared registry plus two Fast-defined entries
(`src/tuning_presets.cpp:20–32`; `include/datapump/tuning.hpp:50–53`;
`src/gui/matrix/test_suite_plan.hpp:24–36`). The Console default is **HF
common** (`controller.cpp:647–649`). All `[documentation]`.

| Option (label) | Doppler width | Excess delay |
| --- | ---: | ---: |
| None 0Hz 0ms | 0 | 0 |
| Acoustic worst 0.5Hz 35ms | 0.5 Hz | 35 ms |
| Sub9 best 0.001Hz 0.005ms | 0.001 Hz | 0.005 ms |
| Sub9 moderate 0.005Hz 0.05ms | 0.005 Hz | 0.05 ms |
| Sub9 worst 0.05Hz 5ms | 0.05 Hz | 5 ms |
| HF best 0.1Hz 0.5ms | 0.1 Hz | 0.5 ms |
| HF typical 0.5Hz 1ms (Gaussian rays) | 0.5 Hz | 1 ms |
| HF common 1Hz 2ms | 1 Hz | 2 ms |
| HF moderate 10Hz 6ms | 10 Hz | 6 ms |
| HF worst 30Hz 7ms | 30 Hz | 7 ms |
| Aurora best 10Hz 3ms | 10 Hz | 3 ms |
| Aurora worst 55Hz 11ms | 55 Hz | 11 ms |
| EME focused 6Hz 0.5ms | 6 Hz | 0.5 ms |

The width is the full two-sigma extent of a Gaussian Doppler spectrum
(`tuning.hpp:44–46`; MM:3512–3514). Matrix simulates every non-zero
declaration as two Gaussian paths (`link_plan.cpp:254–260`). There is no
VHF, UHF, line-of-sight or satellite entry; the VHF and UHF presets use
**HF best** (`controller.cpp:208–227`).

### Six quantities the documents keep apart

| Quantity | How it is declared | What the receiver does with it | Where |
| --- | --- | --- | --- |
| Doppler spread (diffuse width) | Doppler / delay dropdown | Chooses spacing and tone length; widens energy apertures; enters the covariance | MM:3512–3523; `tuning.hpp:39` |
| Common Doppler shift from propagation | Not declared; a diagnostic `--common-doppler-hz` exists | Three whole-word hypotheses at 0 and ±0.390625 Hz on disciplined long holds only | MM:1629–1640; `fsk-long-duration.md:986–1016` |
| Constant radial motion | Fixed Doppler text field | Adjusts the RF dial value shown to the operator | MM:1384–1391; `tuning.hpp:11–14` |
| Oscillator offset | Baseband osc. and Shift osc. dropdowns (pairwise ppm) | Sets the carrier search radius and the receive geometry | MM:1379–1383, :3055–3061 |
| Oscillator drift (slew) | Environment dropdowns or Slew override | Rate-bounded search above | MM:3014–3085 |
| Sample-clock error | Same oscillator declaration | Clock trials and a static ±100 ppm allowance | MM:1432–1433, :2464–2468 |

The guide says that a shared station clock does not remove a common
ionospheric shift (MM:1629–1630), that the spread declarations do not describe
slow motion of the carrier centre (MM:3742–3753), and that a ppm tolerance is
not a measurement of rate (`link_plan.hpp:37–39`). The research note records
that a fixed centre missed a 0.70 Hz common shift even with a disciplined
reference (`fsk-long-duration.md:988–989`) `[measured]` (synthetic replay),
and that each word uses a single common-Doppler hypothesis, so motion between
the planes is a different problem (`fsk-long-duration.md:1014–1016`).

### Fixed Doppler

- **What it is.** A static radial-velocity calculator. Positive velocity means
  receding and lowers the carrier. The header says it is neither transmit
  precompensation nor drift tracking, and that a reflected path's effective
  velocity is supplied by the caller with no round-trip multiplier
  (`tuning.hpp:11–14`) `[documentation]`.
- **Input.** Text up to 128 bytes: a velocity in `c`, knots, mph or kph, or a
  signed percentage shift; the magnitude must be below light speed
  (`src/tuning.cpp:9–40`). Presets are zero and ±100 knots, mph and kph
  (`controller.cpp:127–129`).
- **Effect.** The planner uses the adjusted RF shift for oscillator sizing and
  keeps the nominal dial for the keyed channel (`controller.cpp:134–138`,
  `:1577–1615`; `link_plan.hpp:62–64`). The link command carries the nominal
  `--shift` and a separate `--doppler` (MM:1389–1390;
  `src/gui/launch_command.cpp:328`, `:423`). At 450 MHz, 100 knots gives
  449,999.922780 kHz (MM:1388), a shift of about −77 Hz `[derived here]`.
- **When it is unavailable.** Zero RF shift, Sub9, or an explicit carrier
  below 9 kHz (`controller.cpp:130–133`); the field is then disabled
  (`controller.cpp:603–607`, `:1795`).
- **What it leaves alone.** The keyed channel identity is unchanged by fixed
  Doppler compensation, receive IF translation, drift trials and oscillator
  error (MM:413–416; SPEC:406).

### EME Doppler handling

The EME documents delegate the bulk shift. The focused spread applies around
the tuned carrier and bulk lunar Doppler is to be compensated at the station
(MM:4428–4429); the coarse-tune mode asks for separate headroom for it
(MM:4563); **EME Focused** models a 6 Hz diffuse channel around the
compensated carrier (MM:4638–4639). Lunar delay is handled as a timing
declaration: an **Offset** of 2,564 ms and replays with about 2.56 s of delay
(MM:1257, :4445–4446; `docs/clock-sync.md:14–18`). All `[documentation]`.

## 5. Timing

| Item | Value | Where |
| --- | --- | --- |
| UTC address search, default | Six seconds early to six seconds late for each possible DATA onset | MM:1219–1222; `modem.hpp:167–173` |
| Address limit | 32 candidate addresses (46 for long apertures, 8 openings) | `modem.hpp:175–179`; MM:1192 |
| Launch grid | Reference profile on even Unix UTC seconds; compact profiles every 2.048 s from the Unix epoch; planner caps the launch period at 2.048 s | MM:1204–1211; `modem.hpp:165–166` |
| Late entry | A receiver can join at a later whole DATA word | MM:1228–1229 |
| What shares the six seconds | Clock error, propagation and timestamp error | MM:1244–1245 |
| Clock sync declarations | `C` clock error per station, `R` delay width, `D` expected one-way delay, `A` audio lag per station (default 70 ms) | MM:1253–1258; `include/datapump/clock_sync.hpp:17` |
| Window with declarations | `H = 2C + R/2`; capture minus scheduled start lies in `[D − H, D + H + 2A]`; at most a 12 s budget | MM:1267–1274 |
| Console presets | Clock sync: Default, 0.1, 1, 10 ms. Region: 1, 10, 20, 75, 150, 400 ms. Offset: 0–5 ms and 2,564 ms. Audio error: 0–500 ms. All editable | `controller.cpp:531–534` |
| What narrowing does | Filters addresses only; does not refine the timing grid or lower thresholds | MM:1277–1279 |
| Sample-clock slip | Trials at zero and signed endpoints; static allowance up to ±100 ppm on held-tone power search; nine clock trials on coded MFSK | MM:1432–1433, :2464–2468, :3551–3552; `receiver.hpp:105–111` |
| Cost example | 62.5 tones/s with 0 and ±100 ppm clock trials ran at 1.40–1.47 s of work per second on a Ryzen 5 PRO 5650U, a backlog | MM:1305–1365 `[measured]` |
| Timing step | Specification proposes one eighth of the phase interval; a study used a 0.25-sample grid over ±64 samples | SPEC:473; `_ref/algorithms-matrixModem/fsk-timing-coverage.md:40–48` |
| Continuation | After acquisition, successor slots are checked near the established timing with a slip allowance | MM:3410–3413, :4513–4515 |

All `[documentation]` unless marked. **UTC source:** the code reads
`std::chrono::system_clock::now()` (`src/matrix/audio.cpp:230`, `:459`,
`:1327`; `src/gui/matrix/controller.cpp:2170`, `:4945`). Capture dating is
classed as unavailable, provider timestamp or ingress estimate
(`receiver.hpp:24`; MM:1240–1243). The guide states that the computer's UTC,
the audio sample rate and RF phase are independent (`docs/clock-sync.md:3–4`)
and that the oscillator settings neither connect GPS hardware nor discipline a
clock (`docs/oscillator-models.md:10–11`). RF sensitivity and device timestamp
error are stated as unmeasured (MM:1303).

`[review inference]` Radial motion also scales the received time base by the
same fraction as the carrier. Nothing in the repository discusses this, but
the mechanism that would absorb it is the sample-clock allowance, not the
carrier search.

## 6. Link planner inputs and energy thresholds

**Inputs** (`link_plan.hpp:27–78`; MM:1375–1391): transmit power (held in
dBm), net path loss (default 154 dB, limit 600 dB), noise density
(default −174 dBm/Hz), reserve (default 3 dB), RF shift, baseband and shift
oscillators, spread preset, environments, optional slew override, carrier,
tuned RF error, IF radio, receive IF mode and FHSS. The Console starts from
2 mW, 130 dB, −137 dBm/Hz and 10 dB (`controller.cpp:544–573`). There is no
antenna gain, range or elevation input; loss is a single entered number
`[documentation]`.

**Arithmetic** (MM:1397–1401; `link_plan.cpp:298–299`): received dBm is
transmit dBm minus loss; C/N₀ is that minus the noise density; word energy over
noise density adds `10·log10(word seconds)` `[documentation]`.

**Threshold model** (`link_plan.cpp:27–28`, `:419–435`; MM:1403–1419). The
planner calls this provisional and uncalibrated.

| Term | Value |
| --- | --- |
| Base | 26 dB block E/N₀ for 64 flat cells |
| Cell count | `+ 5·log10(cells / 64)` |
| Occupied Doppler width | `+ 5·log10(1 + (width / bin spacing)²)` |
| Delay overlap | `− 20·log10(1 − delay / tone duration)` |
| Smaller pools | Contrast allowance for shared tones |
| Compact blind acquisition | `+ 10·log10(8.5 / 6.7)`, about 1.03 dB |
| Energy cutoffs | 6.7 default, 8.5 compact acquisition, 7.2 long acquisition, 9.5 wide support, 20 coherent (`receiver.hpp:26–31`, `:90–91`) |

No table of C/N₀ per profile exists. From the model, for the flat reference
profile before losses and reserve `[derived here]`: one copy is 32 cells and
5.12 s, so 26 − 1.5 − 7.1 = 17.4 dB-Hz; two copies are 64 cells and 10.24 s,
so 26 − 10.1 = 15.9 dB-Hz.

Stated reference points: 1 mW through 175 dB at −174 dBm/Hz is −1 dB-Hz
(MM:263–265) `[derived]`; flat checks at 13 and 10 dB-Hz with misses near the
8.5 cutoff (MM:2633–2660) `[measured]` (synthetic); 22 dB block E/N₀ recovered
115 of 120 at 0.5 Hz spread and 46 of 120 at 20 Hz (SPEC:109) `[measured]`
(synthetic); the EME preset has 28.87 dB margin at 0.512 s (MM:3621–3624).
Automatic rate choice allows 6 dB more airtime or energy than the best viable
reference, or 9 dB for coded MFSK that halves tone residence (MM:2216–2219).

Preset link budgets `[derived here]` from `controller.cpp:208–227`: VHF and
UHF are 40 W through 200 dB at −174 dBm/Hz, so 20.0 dB-Hz; HF is 2 mW through
140 dB at −146 dBm/Hz, so 9.0 dB-Hz.

## 7. Encryption and addressing under amateur rules

- **Encryption is always applied**, with either the published amateur key
  built into the software or a loaded keyfile (`_appraisal/matrixModem.md:97`).
  The Console **Security** choice is **Public Amateur** or a private keyfile
  entry (`controller.cpp:511`; MM:77–81, :124–125). The guide states that the
  built-in Amateur key is public (MM:347). The "No Encryption" presets in
  `_tests-MatrixModem.md:2` and `:86` correspond to the public key
  `[review inference]`.
- **Ciphers.** AES-256-CTR with Serpent-256-CTR keystreams (SPEC:406).
- **Public Amateur limits.** Compact text up to 64 bytes or raw bits (1 to
  890); no file. There is no authentication tag, checksum or replay protection
  on these messages (MM:98–99, :115, :124; `docs/security.md:65–76`).
- **Identification.** With Helper or Aux only enabled, the callsign is sent
  publicly even in private mode, up to 16 printable ASCII characters
  (MM:361–363; `screen.cpp:316`). Without the Helper, a Matrix message carries
  no callsign field `[review inference]`.
- **Channel identity.** The keystream depends on namespace, key, waveform,
  nominal channel and **FEC Channels** (labels 0–10 or a suggested five-digit
  number; MM:344–346, :387–397). The carrier is rounded to the nearest
  multiple of the smaller of 25 Hz and 40 % of the nominal modulation
  bandwidth (MM:403–408). Both stations must therefore agree on the nominal
  dial, and Doppler correction does not change the channel (MM:413–416).
- **One transmitter per address** for a given key and namespace
  (MM:1284–1296). With one public key on a shared transponder, two stations
  launching on the same grid point and channel collide `[review inference]`.
- **Transmit noise** uses a temporary random key (MM:350–357).
- **Regulatory statements.** The FHSS modes are labelled "Fake", and the guide
  says its examples do not establish regulatory compliance (MM:432–438). The
  original brief warns that spectral containment by itself does not qualify
  the private-key, hopping or one-way profiles for amateur use
  (`_appraisal/matrixModem.md:129–131`). The 26 dB and 2.8 kHz figures are the
  only regulatory references in the waveform text (MM:2322–2326). Nothing
  addresses satellite-service rules or transponder band plans.

## 8. GUI

**Toolkit and structure.** One shared C++ application with native FLTK and Rev
adapters, plus terminal (ncurses), framebuffer (SDL) and web frontends
(`docs/gui-architecture.md:3–18`; `docs/gui-contract.md:3–7`). New functions
are declared once as field and command identifiers in
`src/gui/ui_contract.hpp` and appear in every frontend
(`docs/gui-architecture.md:128` onward). GUI source is in `src/gui/`.

**Tabs** (`src/gui/ui_contract.hpp:13`; `src/gui/screen_console.cpp:20–28`):
Console; and, in Developer mode, Modem details, Sim / live, Matrix Modem,
Matrix Simulation, Matrix Processing, Matrix Transmission and Test Suites;
plus Matrix FHSS. A **Modem** dropdown selects Fast, Legacy or Matrix
(`docs/gui-contract.md:12–17`). The Matrix window opens at 1244 × 840
(`docs/gui-contract.md:640–643`).

**Console rows** (`src/gui/matrix/screen.cpp:196–349`; options from
`src/gui/matrix/controller.cpp:429–649`):

| Row | Controls and options |
| --- | --- |
| Link, first row | **TX power** with **Unit** (W, mW, uW, dBm; presets 100 W to 1 uW, Sub9 50 mW, EME 1.5 kW). **Loss (dB)** (60–270 and named Sub9 and EME values). **Noise (dBm/Hz)** (HF 1.8 MHz −108 through HF 50 MHz −153, VHF 144 MHz −165, UHF 420 MHz −173, Sub9, EME −178). **Margin (dB)**. **Carrier frequency** (Auto and Sub9 presets). **FHSS** (Off, Fake: FCC, Fake: EU, Fake: List). **FHSS dwell** (Auto, 0.4–40 s) |
| Link, second row | **Baseband osc.** (Off and the baseband-capable classes). **Baseband env.** (developer). **Shift osc.** (Same Baseband reference, Off, all six classes; default IC-7100). **RF env.** (developer). **Doppler / delay** (13 options). **RF shift** (0, 1, 3.5, 7, 10, 14, 28 MHz, low-power band entries, HF 30 MHz, VHF 144 MHz, UHF 450 MHz, EME 5.8 GHz). **Fixed Doppler** (text) |
| Timing row | **Clock sync**, **Region**, **Offset**, **Audio error** (editable durations) |
| Command and presets | **Link command** with **Load** (developer, multi-line), QR code and **QR brightness**, **Select preset** (Acoustic, Sub9, EME, HF, VHF, UHF) |
| Security | **Security**, **Encryption key entry**, Open and Generate keyfile, **FEC Channels** |
| Helper | **Helper Carrier Power**, **Ratio Limit**, **Callsign**, **Aux only** |
| Operation | **Operation** (Simulation, Live audio, Live duplex audio), Transmit, Cancel, **Transmit noise**, **Lead-in repeats** (developer), **DSP workspace** (developer), GPU toggle, Clear received, **Quiet slots** (1 or 2) |
| Display | Text and bit editors, received-message list, I/Q scope, waterfall, per-tone phase plot |

Environment options are Auto, Steady room, Indoor HVAC, Rapid thermal change,
Verified GPSDO lock and Offset only (`controller.cpp:232–239`). The developer
**Matrix Modem** tab adds Waveform profile, Position pool, Compute, Audio
device, **Radio IF (Hz)** (Off, 27, 144, 432 MHz), **IF radio oscillator**,
**Tuned RX error (±Hz)**, **Receive IF** (Auto, Ordinary IF, Wide IF, Wide
EME · coarse tune), Nominal shift, **Slew override (Hz/s)**, copies, cells per
tone and Address epoch (`screen.cpp:419–461`; `controller.cpp:608–616`).
**Matrix Simulation** holds manual carrier error, drift, clock error, Doppler
width and delay (`screen.cpp:490–502`).

**How presets and dependent controls behave** `[documentation]`:

- A preset is a stored link command string (`controller.cpp:208–227`). The
  selector shows the chosen preset briefly and returns to **Select preset**;
  a complete command starts from default IF, tuner and timing settings and a
  partial one edits only its fields (`docs/gui-contract.md:228–234`;
  `controller.cpp:3769`).
- **Fixed Doppler** is created disabled and enabled only when available
  (`controller.cpp:603–607`, `:1795`).
- **RF env.** is disabled with an explanatory value ("Whole-link mode",
  "Shared reference" or "Off") when it cannot apply, and oscillator options
  gain their percentage, ppm and interval in the label
  (`controller.cpp:1616–1647`).
- **Lead-in repeats** is disabled and shows "Auto · Off"
  (`controller.cpp:446–453`).
- A rejected FHSS list disables Transmit until applied
  (`docs/gui-contract.md:169–193`).
- The contract asks that unsupported or unconfigured actions stay visible,
  unavailable and with their reason (`docs/gui-contract.md:647–650`), and that
  behaviour be shared across frontends.

**Pasted text and untrusted input** `[documentation]`:

- The link command is parsed without shell expansion or process execution,
  and importing validates parameters without submitting the draft
  (`docs/gui-architecture.md:58`, `:86–89`). It is limited to 24,576 bytes
  (`src/gui/fhss_profile.hpp:19`), with repeated options rejected
  (`src/gui/launch_command.cpp:331–334`).
- Field limits are explicit: 64 bytes for the carrier, 128 for Fixed Doppler
  and the timing durations, 40 for the slew override
  (`screen.cpp:211–213`, `:240–262`, `:453`); FHSS lists take 2–512 values within
  16 KiB (MM:445–448).
- Received data is never executed or used to choose a path, endpoint or
  command; received text passes an allowlist of ASCII letters, digits and a
  few punctuation marks (`docs/security.md:3–5`, `:11–18`).
- Other untrusted display text is rendered as literal cells, and pastes over
  4 MiB are rejected whole (`docs/frontend-interfaces.md:99–108`).

**What does not exist** `[documentation]`, confirmed by search of `src/`,
`include/`, `cmake/` and `tools/`:

- **Radio control.** No CAT, CI-V, Hamlib or serial-port code. The only
  `termios` use is the terminal frontend (`src/gui/backend_ncurses.cpp:33`).
  `include/datapump/matrix/radio.hpp` holds power calibration only. The guide
  says Matrix does not command the external tuner (MM:4562–4563) and that a
  real radio backend would have to apply and confirm VFO commands, naming
  Hamlib as a suitable existing library (MM:4607–4611). The EME tuner is a
  simulation (`include/datapump/matrix/session.hpp:89–94`).
- **Orbit, map or location code.** No TLE, SGP4, ephemeris, map, locator or
  latitude and longitude input.
- **Uplink and downlink as separate frequencies.** The planner has one RF
  shift and an optional IF radio frequency (`link_plan.hpp:32`, `:52–53`). No
  handling of an inverting transponder was found in the guide.

## 9. What is already written about satellites, moving platforms and Hz/s rates

| Topic | Statement | Where |
| --- | --- | --- |
| Satellite tab idea | A Matrix SSB satellite tab would rely on predictive fixed Doppler, beacon reception, or a repeater "radar" echo if distance suffices; keyed FSK and high sensitivity might let omnidirectional stations share a linear transponder | `FURTHER-agents.txt:33–45` (agents must not edit this file, `:5–6`) |
| Satellite line of sight (Fast FM) | A satellite link can have a large common shift; the audio model assumes the radio has tuned it; reflected paths can differ in Doppler; a full pass is not characterized | `docs/channel-models.md:244–247`, `:268–270`; `docs/fast-snr-presets.md:836–839`; `docs/gui-contract.md:430–434` |
| Qualification scope | Satellite Doppler tracking is outside the Fast RF qualification | `docs/validation.md:747–749` |
| Derivative devices | Simple derivative modems intentionally lack Doppler tracking and are not for fast-moving vehicles | `docs/frontend-interfaces.md:210–212` |
| Satellite Doppler rate | A table row gives 0.045, 270 and 130 ppb/s for geostationary, 600 km and 1,200 km orbits, handled by device precompensation (second-hand, from a draft 3GPP report) | `_ref/oscillator/Fable-5.2/40-statistics-standards-and-search-practice.md:192` |
| FT8 through a transponder | FT8 through a low-orbit transponder tolerated a correction timing error of 0.17–0.26 s; 24 of 33 periods decoded at about 0.11 Hz/s residual drift (one operator, one satellite) | `_ref/algorithms-matrixModem/Fable-5.2/reviews/review-ft8-q65-design.md:237–239`, `:1031–1034` |
| FT8 drift tolerance | Full decoding to 0.08 Hz/s at threshold, 0.5 Hz/s at +5 dB, 0.7 Hz/s at +10 dB | same file, `:230–234` |
| QO-100 users | Worst stations among QO-100 satellite FT8 users drifted about 250 Hz in several minutes, about 0.5 Hz/s; the moving element is not stated | `_ref/oscillator/Fable-5.2/31-tcxo-transceivers.md:111` |
| Other search practice | WSPR searches ±4 Hz over 110.6 s; a Mars entry receiver searched ±100 to ±800 Hz/s open loop and tracked ±7.5 to ±20 Hz/s | `40-statistics-standards-and-search-practice.md:182`, `:191` |
| EME | Bulk lunar Doppler compensated at the station; 6 Hz spread; 2.56 s delay; 70 Hz/s ramp test | MM:4429, :4445, :4563, :4616–4634 |
| Meteor burst | Shift of order 20 Hz at 40 MHz from trail drift; head echoes may span the audio band; a proposal of tens of Doppler bins for ±30 Hz | `_ref/algorithms-matrixModem/Fable-5.2/meteor-burst.md:124`, `:277–278`, `:414` |
| Aircraft scatter | Up to ±50 Hz at 250 m/s on a 30 MHz path, sweeping through zero (retired Robust research) | `_ref/highFidelity-triple_Robust_Modem/Fable-5.2/25-groundwave-30mhz.md:222`, `:265` |

All are `[documentation]` of what the repository records; the underlying
figures carry their own labels in the cited notes. `[derived here]` from the
repository's own row: 270 ppb/s is about 39 Hz/s at 145.9 MHz and 117 Hz/s at
435 MHz, roughly 70 times the IC-7100 Auto allowance of 4 ppb/s. An
uncorrected rate of that size gives `S·T/2` of 30 Hz over a 0.512 s word and
300 Hz over 5.12 s at 435 MHz. These describe the uncorrected rate, not the
residual after prediction, and the coordinator's own kinematics in
`_ref/satellite/Fable-5.2/calc/` should take precedence over this second-hand
row.

The Matrix guide itself does not mention satellites, aircraft or meteors.

## 10. Stated design preferences that would constrain a satellite mode

| Preference | Statement | Where |
| --- | --- | --- |
| Receiver-side adaptation, unchanged transmit format | The receive mixer and external tuning can change independently of the radiated tone pool, keyed schedule and transmit frequency; the rate-bounded search preserves the on-air format and UTC search; the oscillator options change only the planner, the search or station set-up | SPEC:394–402; MM:3102; `_ref/oscillator/Fable-5.2/60-possible-implementations.md:49–51` |
| Both peers derive geometry from shared declarations | No reconfiguration exchange, no length packets, no added bits | SPEC:290–291; `_appraisal/matrixModem.md:89–105` |
| Hypotheses inside a shared transform | The processing diagram dechirps a broad offset and drift bank and then uses an FFT or a Tensor Core matrix DFT across each candidate's tone sums; short-aperture evidence is shared across onsets, carrier bins, addresses and words | SPEC:17, :559–578 |
| Complete search | Every direction and change of rate inside the declared bounds is covered, including inside a tone | SPEC:362–382, :627 |
| Modest loss over drastic failure | Extra work, lower throughput or reduced efficiency is acceptable to avoid a serious sensitivity loss or backlog; credible theoretical failures get the same attention as observed ones | SPEC:15; `FURTHER-agents.txt:348` |
| A bound is not a trajectory | A frequency specification does not determine its time course; a drift law needs separate evidence; the user rejected an assumed sinusoid and asked for percentage dropdowns in place of Hz/s entry | SPEC:19; MM:3296–3297; `FURTHER-agents.txt:78–91` |
| Keep quantities separate | Oscillator bound apart from common propagation shift | SPEC:21 |
| Computational ceiling first in automatic mode | **Default (fastest)** seeks the fastest qualified complete receiver; the worker budget is twice the hardware threads; challenging cases must not accumulate backlog | `AGENTS.md` ("Prioritize receiver computational ceiling in automatic mode", "Preserve the full receiver CPU budget"); SPEC:547–549 |
| Native C++ only | Modem, receiver state and audio are compiled and in-process; Python may only launch and analyze | `AGENTS.md` ("Keep intensive processing in the native application") |
| Physical completion and input hardening | Completion from scored quiet; received content never selects geometry, paths or commands | `AGENTS.md` ("Shared contracts"); `docs/security.md:3–5` |
| Shared GUI behaviour | One declaration in `ui_contract.hpp` serves all frontends; unavailable actions stay visible with a reason | `docs/gui-architecture.md:128` onward; `docs/gui-contract.md:647–650` |
| Bounded testing | Hierarchical, minimal statistical tests with predeclared strata; no routine long runs | `AGENTS.md` ("Robust architecture and intensive checks") |
| Research is retained | Material under `_ref/` and `_appraisal/` is not deleted or condensed; theoretical calculations are kept and labelled | `AGENTS.md` ("Prevent accumulation") |

All `[documentation]`.

## Gaps and ambiguities found

1. **Research notes describe an older slew table than the code.** The
   oscillator options note lists the IC-7100 at 10 % / 5 min, 30 % / 5 min and
   50 % / 1 min (0.33, 1.0 and 8.3 ppb/s) and locked GPSDO rows built on
   0.0001 ppm (`60-possible-implementations.md:21–28`), and the long-duration
   note describes the same older IC-7100 values
   (`fsk-long-duration.md:870–879`). The code and guide now hold 30 % / 5 min,
   24 % / 1 min and 100 % / 1 min (`link_plan.cpp:127`; MM:3037). Use the code.
2. **Two GPSDO offsets coexist.** The registry holds 0.0001 ppm
   (`tuning_presets.cpp:17–19`) while unverified environments substitute 0.5,
   0.2 or 0.1 ppm (`link_plan.cpp:128–130`, `:160`). The Console label alone
   does not show which applies; Auto picks Verified lock.
3. **"Indoor operation" and "Indoor HVAC" name the same tier** (MM:3017,
   :3033 against `controller.cpp:235` and the `indoor-hvac` option).
4. **No single carrier grid step is stated.** It is 6.25 Hz, 31.25 Hz, a
   half-bin endpoint grid or 0.390625 Hz depending on the geometry.
5. **No C/N₀ threshold table per profile.** Only the provisional 26 dB model
   and scattered replay points exist; the planner calls the model uncalibrated
   (`link_plan.cpp:421–423`).
6. **Fixed Doppler is one static value on one RF shift.** There is no rate,
   no time dependence, no second (uplink or downlink) frequency and no
   statement about transponder inversion.
7. **A time-varying common propagation offset has no mechanism of its own.**
   The guide says it needs its own allowance (MM:3109–3110). Today it could
   only be folded into the Slew override or the Tuned RX error, both of which
   are oscillator-side declarations.
8. **The 1,000 Hz/s override limit is an input bound, not a capability.** The
   legacy drift input stops at 1 Hz/s (`link_plan.cpp:74–75`), and the only
   tens-of-Hz/s evidence is one synthetic EME replay on the 32 kHz capture.
9. **Known trajectory with small error is not a described case.** The search
   structures cover an unknown bounded rate or an unknown quadratic, not a
   supplied prediction with a residual.
10. **Time-base scaling from radial motion is not discussed**; only
    oscillator-caused sample-clock error is.
11. **The IC-7100 figure is specified at 430 MHz.** Its use elsewhere is an
    assumption (MM:3735–3737), the Auto slew rests on one IC-705
    (MM:3042–3045), and the oscillator research finds that the tiers miss
    transmit heating, warm-up and steps
    (`_ref/oscillator/Fable-5.2/50-allowances-against-the-evidence.md:27–36`,
    `:65–69`).
12. **No radio control, location input, orbit code or measured UTC quality.**
    UTC is the system clock and its error is declared by the operator.
13. **Clock sync presets** jump from 5 ms to 2,564 ms of Offset; the field is
    editable.
14. **Presets and bands.** VHF and UHF presets use 144 and 450 MHz, 200 dB and
    the HF best spread (`controller.cpp:208–227`). There is no satellite band
    entry in the RF shift list or in `_appraisal/NotableFrequencies.md`, and
    no line-of-sight spread entry other than **None**.
15. **`_tests-MatrixModem.md` does not match the GUI.** Its eight presets and
    rows (Helper power, an amplitude-modulation row, 1x or 3x margin, one
    "Symbol_burst" FHSS value at `:39`) differ from the six Console presets
    and current rows.
16. **Terminology.** "FEC Channels" in the guide and GUI appears as "CDMA
    channel" wording in a specification anchor (SPEC:406). The specification
    mentions two quiet blocks in places while one is the default (SPEC:485;
    `receiver.hpp:26`).
17. **`docs/link-planner.md` documents the retired Robust planner**, and
    `Page::planner` remains in the enum; the Matrix plan lives on the Console
    and Matrix Modem tabs.
18. **A top-level `gui/` directory holds only stale bytecode**; the GUI is in
    `src/gui/`.
19. **Scope statements disagree in tone.** One guide says derivative modems
    intentionally lack Doppler tracking (`docs/frontend-interfaces.md:211–212`)
    while Matrix carries several bounded-motion searches. The first is about
    simple derivative devices.
20. **Regulatory treatment is thin.** The repository has no text on
    satellite-service rules, identification on a transponder or transponder
    power-sharing etiquette.
21. **Not read in full.** `docs/validation.md` (over 20,000 lines) and the
    later parts of MM (after line 4724) were searched but not read end to
    end. An absence reported here means "not found by search".

## Brief

The coordinator's brief, reproduced:

> Read this repository (no web research needed) and write a reference note on everything in the existing Matrix Modem documentation, specification, research and code that bears on operating through a satellite with large, fast-changing Doppler shift. Repository: /home/user/___quick/p/_cur/dataPump/pumpModem
>
> First read the shared brief at /home/user/___quick/p/_cur/dataPump/pumpModem/_ref/satellite/Fable-5.2/reviews/research-brief.md for the project context, evidence labels and rules (its web-source rules do not apply to you; cite repository paths with line numbers or section headings instead, and label claims `[documentation]`, `[measured]` or `[derived]` as the repository itself presents them).
>
> Objective: the coordinator is writing research documentation on satellite Doppler compensation and needs an accurate, sourced picture of what the modem already does and assumes, so that the satellite research is stated in the modem's own terms and does not contradict or duplicate it. Be exact; quote parameter values with their file and line.
>
> Places to read (search further with grep for Doppler, drift, slew, offset, curved, chirp, satellite, EME, IC-7100, CI-V, CAT, hamlib, rigctl, UTC, clock, sample-clock):
> - docs/matrix-modem.md (very large; use grep -n '^#' to find sections, then read the relevant ones): "UTC addressing and acquisition", "Configure from the link budget", "Automatic weak-link planning", "Preferred FSK rates in Auto", "Wide-offset SSB links", "Curved carrier search for longer words", "Carrier slew without a prescribed shape", "Radio restart during DATA", "Daily carrier motion and adaptive apertures", "Free-running crystal wide receive IF", "Choose a waveform from the declared spread", "Matrix RF hopping", "EME converter and receiver tuning", "Frequency and FEC channels", "Observer/RX time", "DSP workspace".
> - _appraisal/matrixModem-FSK.md (the specification) and _appraisal/matrixModem.md (original brief), _appraisal/EME.md, _appraisal/NotableFrequencies.md, _tests-MatrixModem.md (the console presets: which dropdown rows exist and their values).
> - docs/oscillator-models.md, docs/channel-models.md, docs/clock-sync.md, docs/link-planner.md, docs/gui-contract.md, docs/gui-architecture.md, docs/frontend-interfaces.md, docs/helper-carrier.md, docs/helper-eme-measurement.md, docs/spread-spectrum-controls.md, docs/security.md (pasted/received content rules).
> - _ref/oscillator/Fable-5.2/README.md and 31-tcxo-transceivers.md, 50-allowances-against-the-evidence.md, 60-possible-implementations.md (what slew and offset allowances exist per oscillator class).
> - _ref/algorithms-matrixModem/ (fsk-long-duration.md, fsk-timing-coverage.md, fsk-search-validity.md, fsk-common-doppler-weights.cpp and the Fable-5.2 notes) where they define carrier-offset, drift or common-Doppler handling.
> - gui/, src/, include/: which GUI toolkit; what tabs exist; what the Console tab's dropdowns are (their names and option lists); whether any radio control (CAT/CI-V/Hamlib) exists in the application or only audio; whether any map, satellite, TLE or orbit code exists; how the modem obtains UTC.
>
> Key questions to answer, each with file and line references:
> 1. Waveform facts: sample rates, cell durations, tone spacings and rates, positions and total bandwidth, word durations for each profile, hop/dwell structure, keyed phases, quiet-slot completion.
> 2. What carrier frequency offset range the receiver searches today, per oscillator class and per configuration ("wide-offset SSB", "wide receive IF"), and at what grid step.
> 3. What drift (Hz/s), curvature or slew the receiver searches or tolerates today, with the numbers (per class and word length), how the search is structured (affine, curved, unshaped slew, restart), and what it costs.
> 4. How "Doppler" is declared today (the Doppler/delay-spread dropdown: all options and their numeric values) and the difference the documents draw between Doppler spread, common Doppler shift, oscillator offset and oscillator drift. Anything called "fixed Doppler correction" or EME Doppler handling.
> 5. Timing: UTC address search (±6 s?), launch grid, sample-clock slip hypotheses, how timing error and time-scale are handled.
> 6. The link planner's inputs (path loss, power, noise, margin) and what C/N0 or energy the reference profiles need for a ten-bit word (any stated thresholds).
> 7. Encryption and addressing options that would matter under amateur satellite rules (the "No Encryption" presets).
> 8. GUI: tabs, the Console tab's dropdown rows and option values, how presets grey out or auto-configure controls today, and the rules in the GUI contract about pasted text and untrusted input.
> 9. Anything already written about satellites, moving platforms, or Doppler rates of Hz/s scale (aircraft scatter, EME, meteor burst).
> 10. Stated design preferences that would constrain a satellite mode (receiver-side adaptation over new transmit formats, hypotheses evaluated inside the decode as a transform, computational-ceiling priority, uniform modest loss over drastic failure, native C++ only).
>
> Output: write exactly one file, /home/user/___quick/p/_cur/dataPump/pumpModem/_ref/satellite/Fable-5.2/reviews/review-matrix-modem-repository-context.md, structured as: title and date line; summary; one section per key question with tables of values and path:line references; a section "Gaps and ambiguities found" (places where documents disagree or a needed value is not stated); and the brief reproduced at the end. Edit nothing else in the repository and do not commit. Do not run builds or tests. Aim for completeness over brevity (3,000–6,000 words).
>
> Your final message: 300–500 words with the facts most relevant to satellite Doppler (search ranges, drift limits, timing allowances, GUI structure) and the gaps.

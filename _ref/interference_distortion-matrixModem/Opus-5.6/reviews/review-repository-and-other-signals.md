# What the repository already does about interference, and which other people's signals share the passband

27 December 2026 · evidence review · Opus 5.6 · read-only study of code and
notes at commit `5d4f09ea`, plus eight web searches. No modem code, test or
build was run or changed.

Labels: `[measured]`, `[derived]`, `[modelled]`, `[standard]`,
`[documentation]`, `[operator report]`, `[simulated]`,
`[review inference]`. "Code" beside a file reference means the behaviour
was read from source, not observed running. Paths are relative to the
repository root unless linked. Arithmetic is in
[the script](scripts/review-repository-and-other-signals.py) and
[its output](scripts/review-repository-and-other-signals.out.txt).

## 1. Findings

1. **The failed JO-97 replay almost certainly had no spectral interference
   treatment switched on.** The receiver has a satellite background estimate
   (`SatelliteFloor`), but it runs only with six frequency windows. The
   logged cutoffs, 7.12593 and 9.05708, equal the formula for exactly one
   window and 19 clock trials to five decimals. Six windows would give
   7.37309 and 9.25280 `[derived]` (§3.2). So that failure does not show the
   existing estimate is inadequate. It shows it was not reached. Whether it
   would have worked there is untested. **It has helped on one real
   recording**: on New York RS-44 audio recentred by +1,615 Hz it recovered
   three words where the ordinary path recovered none. Two other RS-44 inputs
   showed no change `[measured]` (§4.2).
2. **Eligibility for interference treatment depends on search geometry, not
   on interference.** Two narrow gates select the two spectral estimators.
   Most noncoherent profiles meet neither, including the profiles used on
   TO-108 (4 looks), SO-131 (10 looks) and JO-97 (20 looks, one window).
   Frequency-hopping profiles have only a 40 dB burst test that deliberately
   spares narrow lines (§2).
3. **Removing the one line was enough on JO-97.** With retuning, timing,
   search and receiver held constant, a filter that followed only that line
   turned no DATA into a complete reception (10.68 against 9.06). Weighting
   the whole spectrum by its past average scored higher (13.22). Band limiting
   plus frame energy normalisation did not work `[measured, one reception]`
   (§4.1).
4. **On these field cases the likely mechanism is statistical, not lost
   arithmetic precision.** The line held roughly as much power as all the
   noise in the channel (−2.5 to +1.6 dB `[derived]`), which is no strain on
   FP32. But the score is divided by the root of the *summed* row variances,
   and one line can enlarge that divisor by a factor of about 20 in a simple
   illustration `[derived]` (§3.1). Low precision is a separate risk at
   higher levels (§6.4).
5. **The evidence for filtering is thin and mixed.** One JO-97
   reception, one RS-44 transmission at three sites, and injections on two TO-108 noise records:
   0/6 to 6/6 at one alignment, but only 0/4 to 1/4 at another. On RS-44 the
   first-order remedy was retuning by 406.25 Hz, and the filter slightly
   *lowered* the scores of the two strong words (§4).
6. **Filtering has a measured cost.** An ungated normaliser lost a clean
   8 dB-Hz case. A cold research filter lost four words on 432.174 MHz that
   the native one kept. Where the JO-97 line crossed a wanted tone, whitening
   did not recover it in any of 21 windows (§4).
7. **A masked or zeroed slot can count as quiet.** Completion needs only a
   finite score below the cutoff. No interference level is consulted (§3.4).
   An excision filter that blanks a slot could therefore help end a message.
8. **Rate and spacing alone cannot separate Matrix from other users.** Olivia
   32/1000 uses 32 tones 31.25 Hz apart, a Matrix grid. MFSK16 uses 15.625
   baud, a Matrix rate. FT8 uses 6.25 baud, also a Matrix rate. An idle PSK31
   signal is two lines 31.25 Hz apart (§7). What Matrix has that these lack is
   a *keyed, fresh* position for each tone. Even that weakens for long holds.
9. **An ordinary FT8 station can be as strong as the JO-97 line.** That line
   corresponds to about −1 to +3 dB on the FT8 report scale `[derived]`
   (§7.3). But it moves every 160 ms and stops after 12.64 s, so a slow line
   tracker would not see it as a line.

## 2. Every conditioning step on the Matrix receive path

### 2.1 Before the routes divide

| Stage | What it does | Source |
| --- | --- | --- |
| Radio | In DATA and time profiles the software turns off the noise blanker, noise reduction, automatic notch and manual notch, and restores them later. AGC speed is set only for time codes | `src/satellite/rig.cpp:563-578`, code; `_ref/satellite/Astra-6.3/ic-7100.md:180-200` `[documentation]` |
| Capture | Real audio is mixed to complex and reduced to 8 kHz (standard), wider for wide profiles, or 2.56 Hz for below 9 kHz. No automatic gain, limiter, notch or blanker | `src/audio.cpp:848-965`, code |
| Resampler | Windowed sinc, Blackman window (0.42, 0.50, 0.08), cutoff 0.46 of the lower rate (0.475 for wide audio) | `src/resampler.cpp:64-72`, code |
| Sanity | A sample with either part above 10⁶ or not finite becomes a gap, and history is reset | `src/matrix/receiver.cpp:254-258, 6390-6420`, code |

Two files that look like front-end conditioning are not.
`src/matrix/pilot_front_end.hpp` models a radio in *simulation* (Blackman
low-pass at 1,750 Hz, or an IC-7100 filter shape). It never touches live
audio. `src/matrix/tone_observation.hpp` is for the *display*. It marks
impulses by crest factor and shows median tone levels, and nothing it finds
reaches the decoder. Its impulse logic is still a candidate observable for
"what is wrong with this channel" `[review inference]`.

**So nothing between the sound card and the first transform removes a line,
an impulse or a coloured floor** (code).

### 2.2 Route by route

All transforms in this table use a **rectangular window** unless stated.

| Route and profiles | Transform | Conditioning applied | Left unprotected |
| --- | --- | --- | --- |
| **Coded MFSK, all** (`coded_mfsk.hpp`) | 128 samples (16 ms) in 256 points, 32 positions. Or 256 samples (32 ms), 64 positions | Every look scaled to unit RMS over the *whole* 8 kHz complex band (l.282-291). Cubic-envelope fit removes the modem's own pilots at ±1,250 Hz and beacon at +1,500 Hz, when the search aperture leaves room (l.292-326; `guard_projection.hpp:17-46`) | Lines at any other frequency. The scaling cannot tell a line from noise |
| **Frequency hopping (FHSS)** | As above | Adds a burst test: a look more than 40 dB above the lower of two sustained reference levels is zeroed, *unless* one bin holds at least 1/8 of its energy (l.263-281, 327-336) | Any steady line, any tonal burst, any burst under 40 dB. No spectral estimate |
| **Coherent symbol, fixed dial, full bank, ≤10 looks** | As above | `Background`: per-position mean of earlier disjoint symbols, weight down to −20 dB, cap at 16 × median. Active after 3 symbols when peak/median is 4 to 10⁵ (l.121-154, 383-421) | The first three symbols, peaks over 50 dB, sliding lines that move position faster than about 12 symbols |
| **Noncoherent satellite, ≥20 looks, six windows** | As above | `SatelliteFloor` (l.156-239): per-bin running mean and variance, z-scores limited to ±3, used once the spectrum looks "coloured". Replaces windows 1 to 5 only | Window 0, the full moving-carrier aperture, is always untreated. See §3.3 for its limits |
| **Noncoherent, everything else** (<20 looks, or one window, or not a satellite) | As above | Only the unit-RMS scaling, pilot fit and tail check | **All spectral interference.** Includes TO-108, SO-131 and JO-97 as flown |
| **Coherent, >10 looks; partial 16-position bank** | As above | As the row above | All spectral interference |
| **Uncoded and general cells** (`receiver.cpp`) | 512 samples in 1,024 points | Floor = median over positions ÷ ln 2 (l.166-199). Power capped at 8 × floor after averaging cells, with matching radial clip on coherent values (l.1702-1727) | A steady line in one bin adds up to 8 × floor on every tone that lands on it |
| **Wide HF, 32 kHz, 352 positions, no hopping, not long** | As above | Adds a pilot fit at the known pilot frequencies (l.1316-1366, 5270-5285) | Lines elsewhere |
| **Long profiles** (`long_power.hpp`, `project_long` l.3041-3099) | 512 in 1,024 points | Cap at 8 × floor. Subtracts each physical bin's mean over the candidate word, which removes a *stationary* line | A line that slides. On the wander route the mean is taken before the trajectory shift |
| **Long, diffuse paths** (`long_diffuse.hpp`) | 1 to 16 cells, rectangular | Clip at 8, median floor. On one route only (wide offset, 8 kHz, one-cell look) a Hann³ taper is applied when a peak exceeds 4,096 × the floor (36 dB) | Leakage from strong lines on all other looks and routes |
| **Below 9 kHz** (`receiver.cpp:2236-2320`) | Decimated to 2.56 Hz | Clipped, contrast and noise-weighted variants tried in turn, half-bin shoulders as local noise, and a keyed-placement tail check | A line that sits on the wanted position for the whole hold |

`docs/matrix-modem.md:3608-3625` records why Hann³ was chosen for that one
route: a single Hann window was not enough ten positions from a strong tone
between bins `[documentation]`. It is the only taper on a Matrix decision
path that this study found.

### 2.3 Repository findings about these treatments

- Three steady neighbours at −500.75, 186.5 and 752 Hz, each eight times the
  wanted voltage, are a regression case for `Background` `[simulated]`
  (`hf-background.md`).
- FHSS burst rejection added four openings and seven continuations over 108
  paired captures. Cost rose from 1.29 to 1.31 ms per second of input
  `[simulated]` (`docs/matrix-modem.md:5030-5060`).
- An unconditional time normaliser lost a clean 8 dB-Hz RS-44 case. The gated
  form kept 16 of 16 paired clean trials at 8 to 14 dB-Hz. With a fixed tone,
  two 24 dB-Hz trials decoded only with conditioning `[simulated]`
  (`docs/matrix-satellite.md:2213-2306`).
- The estimator's running time was small there. For 540 s of input that decoded
  nothing, 880 to 885 ms against 854 to 884 ms without it. For input with two
  words on both sides, 355 to 370 against 365 to 366 ms `[measured, two runs
  each, one laptop CPU]` (same section).

## 3. How widths, cutoffs and completion depend on these statistics

### 3.1 What one bright line does to a score

For coded MFSK each row is centred on its own mean. The scores of all rows
are then added and divided by the square root of the **sum** of the row
variances (`coded_mfsk.hpp:777-812`, code). Rows are *not* individually scaled
by their own variance.

**A constant gain cancels.** If every look is lowered by the same factor, the
wanted tone, the noise and the divisor all fall together. So the unit-RMS
scaling does not by itself hide a tone behind a *steady* line. It matters when
interference is intermittent (it then lowers bad looks, usually a benefit) and
when a later stage has a fixed scale, such as a cap or integer code
`[review inference]`.

**The divisor does not cancel.** An illustration with JO-97 geometry: 32
positions, 20 looks, an aperture 31 half-bins wide, and a line inside the
aperture of 15 positions. The divisor grows 19-fold for a line at
33.3 dB-Hz and 50-fold at 37.4 dB-Hz `[derived, not a simulation]`. Real loss
is smaller where the line misses a row or adds nearly equally to neighbours.
The direction is clear. A bright row also dominates the sum, so a word can no
longer gather evidence evenly from its many tones.

**The tail check protects against false words, not against misses.** A score
above the cutoff is recomputed from the rows' exact log moment generating
function and can only fall (l.806-831, code).

### 3.2 Cutoffs charge for searches, and reveal what ran

The cutoff for *n* extra hypotheses is √(c² + 2 ln(1+n))
(`carrier_trajectory.hpp:667`, `receiver.cpp:619-671`). Base values are 6.7 for
quiet and 8.5 for compact acquisition. Satellite searches add a factor of
seven for possible calendars. This assumes nearly Gaussian upper tails. The
price of a wider search is therefore small in white noise. In coloured noise
the statistic itself is wrong, and no term in the cutoff sees that
`[review inference]`.

| Replay | Logged quiet / DATA cutoff | Implied trials | Windows | `SatelliteFloor` eligible? |
| --- | --- | ---: | ---: | --- |
| JO-97, 28 Dec | 7.12593 / 9.05708 | 19 | 1 | **No** |
| RS-44, wide search | 6.96229 / 8.92890 | 6 | 6 | Yes, if present in that build |
| RS-44, ±15 Hz | 6.70000 / 8.72593 | 1 | 1 | No |
| TO-108, 15.625 Bd | not needed | – | – | No, 4 looks |
| SO-131, 6.25 Bd | not needed | – | – | No, 10 looks |

`[derived]` from the logs and code. The JO-97 count is 19 clock slopes over
interleave depths one to seven. Six windows would need at least 42 trials.
Caveat: this reads today's source against a field binary known only by hash.
`SatelliteFloor` entered the tree in `7c52fc6b` (26 December, 09:14 local),
after the RS-44 pass and before JO-97. The narrow gate is deliberate.
`docs/matrix-modem.md:3115-3131` records that adding the five extra windows
to narrower links changed existing automatic plans and displaced a useful
weak-signal hopping case.

The statement that existing processing stayed enabled in
`cedar-park-matrix-20261228/interference.md` is therefore true but easily
misread. For this profile "existing processing" meant unit-RMS scaling, the
pilot fit where it had room, and the tail check.

### 3.3 Limits of `SatelliteFloor`, from the code

- It learns from the same looks it judges. Its average spans two tones, so a
  1.28 s tone contributes to its own background `[review inference]`.
- It is indexed by bins of the Doppler-corrected signal. A fixed RF line that
  slides at 17 Hz/s crosses a 31.25 Hz bin in about 1.8 s `[derived]`.
- Its trigger needs a mean above four or more than an eighth of bins under
  0.2, after scaling to unit mean over the *search aperture only*. A line just
  outside that aperture does not trigger it but still leaks and still drives
  the unit-RMS gain.
- Its variance floor of 0.04 starts to compress noise and wanted z-scores once
  a line exceeds the rest of the aperture by about 6 dB. At 10 dB the scale is
  0.45, at 20 dB it is 0.05 `[derived]`. It shrinks everything alike, so this
  matters mainly beside untreated rows or a fixed numeric scale.

### 3.4 Completion

A slot counts as quiet when it has a finite score at or below the cutoff.
Enough such slots in a row close the message: five on satellites, one or two
in console use (`receiver.cpp:5690-5862`, code). `docs/matrix-modem.md:5039`
already warns that interference can look like quiet. Three consequences
follow `[review inference]`:

1. A line that masks DATA produces quiet slots. The RS-44 replay shows it. At
   +406.25 Hz without filtering, real word 4 was scored **quiet** at 3.96
   `[measured]`.
2. Input that is entirely zero has no variance and returns a score of zero.
   Blanked time is thus indistinguishable from silence at this stage.
3. A coloured floor can also hold quiet *open* by raising scores. The record
   has fewer examples: JO-97 quiet scores after filtering were 2.95 to 3.96
   against 7.13 `[measured]`.

A pre-filter that knows it removed something would need a way to say so. The
finding is that no such path exists now, not that a particular one is right.

## 4. Field records where filtering or interference mattered

### 4.1 JO-97, 28 December, second transmission (the best-controlled case)

Source: `measurements/cedar-park-matrix-20261228/interference.md`. One 400 s
recording. Same frequency correction, timing, search and receiver throughout.
3.125 Bd, 62.5 Hz spacing, 61.44 s word. DATA cutoff 9.057.

| Treatment before the receiver | Score | Result |
| --- | ---: | --- |
| None | – | no DATA |
| Band taper and frame energy normalisation | – | no DATA |
| Notch following the one RF line (145,870,365 Hz), two one-pole stages, coefficient 1−0.991^1.5 | 10.68 | complete |
| Reciprocal of *past* mean magnitude (frames i−124 to i−4) | 13.22 | complete |
| Reciprocal of centred mean magnitude (±60 frames) | 13.46 | complete |
| Suppress bins weak against their local history | 13.07 | complete |
| Favour transient peaks, no frame normalisation | 9.31 | complete |

`[measured]`. Spectral filters used 512-point frames, hop 128, periodic Hann
on analysis and synthesis at 8 kHz, flat to ±102 bins and zero by ±116.

**The line.** Its median was 29 to 30 dB above the median bin of a 0.5 s Hann
spectrum before, during and after the message `[measured]`. It crossed the
corrected baseband from −601 to +419 Hz and was the strongest nearby bin in
830 of 960 windows of 64 ms. Its carrier-to-noise density is 33 dB-Hz from the
half-second figure or about 37 dB-Hz from the 64 ms figures `[derived]`. The
4 dB disagreement may mean a line wider than 2 Hz, or merely that the medians
were taken over different bands. Its source is unknown.

**What whitening did in 471 clean windows.** The strongest bin was the line in
405 windows before and none after. It was the wanted tone in 35 before and 320
after. The tone-to-line ratio moved from −5.50 to +8.36 dB, while the tone's
contrast over the background fell from 19.81 to 13.84 dB `[measured]`.

**Confounds.** One reception, with alignment assisted by prior knowledge. The
centred filter uses the future. The notch frequency came from a prior survey.
Scores are statistics, not decibels.

### 4.2 RS-44, 26 December

0.78125 Bd, 31.25 Hz spacing, 1.28 s tones, 122.88 s words. Filter: 512-sample
sine window, hop 256, bin power averaged over ±25 frames, gain
min(1, √(1.5·median/power)), so it only attenuates.

| Search | No filter | With filter |
| --- | --- | --- |
| Nominal centre ±291 Hz | no DATA | no DATA |
| Centre +406.25 Hz | words 2, 3 (14.68, 15.60). Word 4 judged quiet, 3.96 | words 2, 3, 4 (14.25, 14.12, 10.54) |
| ±15 Hz around the found line, with lead-in | words 2, 3 (20.80, 20.21). Word 4 missed, 6.42 against 6.70 | words 1 to 4 (14.26, 18.33, 18.41, 15.33) |

`[measured]`. **Retuning was the necessary step.** The filter then rescued the
weak word 4, and cost the strong words 0.4 to 2.5 score units. The first word
also needed the missing lead-in represented. A later start produced the
plausible wrong text `bdpi`, so a passing score is not proof of a word.
A New Mexico line moved +50 Hz/s relative to prediction, which matches the
software receiver's own centre frequency at 435.600 MHz: a receiver artefact,
not a signal.

**The receiver's own estimate on the same transmission.** Offline replays
through the native receiver, with and without `SatelliteFloor`
(`docs/matrix-satellite.md:2227-2306`) `[measured]`:

| Input, 540 s | Ordinary | With the estimate |
| --- | ---: | ---: |
| New York, nominal centre | 0 words | 0 words |
| New Mexico, +406.25 Hz | 2 words | 2 words |
| New York, +1,615 Hz | **0 words** | **3 words** |

This is the best evidence that an automatic estimate inside the
receiver can work. It also repeats the lesson that no treatment helps at the
wrong centre, and that a case the research filter improved (New Mexico word 4)
was not improved by this one. Limits: the centres were found by a survey the
live receiver does not run, and one transmission underlies every row.

### 4.3 TO-108

**27 December.** No word was recovered from either transmission. With the
known signal *added* to the recorded noise (2 s on, 5 s off, 25 dB-Hz while on):

| Alignment | No filter | With filter |
| --- | ---: | ---: |
| +281.25 Hz, +96 ms | 0/6 | 6/6 |
| −187.5 Hz, +0.1 Hz/s, +163 ms | 0/4 | 1/4 |

`[simulated on measured noise]`. The second result was the same without drift.
Filter: 256-sample sine frames, hop 128, 56-frame blocks, gain
√(R/max(0.35R, P)) where P is the bin's median power and R the median across
the central 81 bins, then a magnitude cap at 6√R. The 25 dB-Hz figure counts
interference as noise. Two noise records were reused, and signals were
injected after the radio and its AGC, so gain modulation is not represented.

**28 December.** A line at 145,931,452 Hz, 29 to 30 dB above the median, 61 kHz
from the JO-97 line. Notch plus whitening produced no confirmed word.

### 4.4 Other records

| Record | What it shows |
| --- | --- |
| `cedar-park…/SO-131-chirps.md` | The wanted tone itself moved −328 to +164 Hz inside a 128 ms hold (median 82 Hz) `[measured]`. **A rule that calls moving energy "not ours" would delete this signal.** An unrelated two-tone signal was already present. Five hand-chosen pairs correlated 0.983 with a *wrong* word |
| `rs44-matrix-20261224` | No filter used. Closed early at `AB`. Fading, polarisation, drive and other users were not separated |
| `rs44-matrix-20261223`, `jo97-matrix-20261223` | No DATA, uplink uncertain, no filter tried. Useful only as background |
| `hf-background.md` | Peak above median: 21 dB (3.573 MHz), 18 dB (7.074), 5 dB (10.131), 11 dB (10.136), 8 dB (14.074), 4.5 dB (144.174), **26 dB (432.174)**, where four 7.8 Hz bins held 45.7% of the power `[measured]` |
| `hf-matrix-replay.md` | Injections at 21 further dials, 336 cases: coherent alone 224, native `Background` 241, cold research filter 240, warm 244. 16 of the 17 native gains were on 432.174 MHz, and the cold filter lost four there. Separate set on later retunes: 4, 27 (native), 29 (filter) of 32 `[simulated on measured noise]` |
| `hf-ft8-replay.md` | 105 FT8 bursts resolved in 25 captures, 55 of them in 48 s at 7.074 MHz `[measured]` |
| `ic7100-field-log.md` | A fixed line near 145.908736 MHz in 48 of 930 quarter-second spectra, against 5 in the spacecraft frame `[measured]`. The blanker and noise reduction were found *on* in one session |

### 4.5 What the field set supports

- Both receiver-made and unidentified lines occur, at 20 to 30 dB above a
  median bin. All cases so far are **steady lines on fairly flat noise**. No
  field record here tests impulses, broadband hum combs or a strong voice
  signal in the same way.
- Averages over seconds, taken from the past, worked as well as centred ones
  in the single case compared (13.22 against 13.46).
- Tuning error and interference must be separated case by case. On RS-44 the
  first mattered more. On JO-97 the second was isolated.

## 5. Interference treatments elsewhere in the repository

None of these is a general pre-filter. Several are tested ideas `(code)`.

| Component | Treatment | What it could teach |
| --- | --- | --- |
| Satellite detector, `src/gui/satellite_detector.cpp:441-483` | `suppress_line`: Hann-windowed 8,192-point spectrum of a one-second visit, interpolated peak, removes a full-visit sinusoid **only if it explains ≥40% of the energy** | Subtraction gated on explained energy leaves clean input untouched. It handles one line, constant in frequency and amplitude |
| Same file, l.120-142 | Noise from the 20% trimmed mean of four side bands. Rejects the visit if a band's mean exceeds 1.8 × its trimmed mean, or bands differ by >6 dB | A cheap "is this background white?" test |
| Same file, l.240-262 | A track must hold in both halves of the burst | Rejects isolated interference by consistency |
| Coherent opening and Satellite Tunnel, `src/fsk_history.hpp:31-52`, `src/tunnel/receiver.cpp:92` | Row scale limits the top eighth at an order statistic, with an exact white-noise law, then caps at 8 | Robust scaling with a *known* null distribution. The main MFSK score has no equivalent |
| Coherent finalist check, `docs/matrix-modem.md:7405-7450` | If ≥1/8 of rows hold a bin over 32 × the scale, or the top eighth of bins holds >70% of power in 3/4 of rows, confirm with a bounded test that can only reject | Detects strong interference after the search. Protects against false words only |
| Helper pilot search, `src/matrix/helper.cpp:60-100` | Peak against the median of 24 side bins, ratio >24, seen twice within half a bin | Local median reference |
| Auxiliary beacon, `src/matrix/auxiliary_monitor.cpp:962-1000` | Each 32 ms look capped at 16, 64 looks summed, threshold 2 × the larger of white level and local median, two blocks agreeing | Per-look caps stop one impulse from deciding |
| Fast FSK, `src/fast/fsk_active_startup.cpp:277-292` | Per-tone threshold: median + max(1.2 median, 8 median absolute deviations, 2 noise) | Order statistics per tone. `docs/fast-mode.md:1722-1735` says coloured or structured interference is *not* covered |
| Fast capture gain | Acts on samples ≥0.70 and ≥0.998 of full scale | Overload is measured before resampling. Matrix has no equivalent action |
| Fast burst repair, `burst_erasure.hpp` | Erasure code for lost rows | Error correction, not signal conditioning |
| Legacy Morse, `src/legacy/morse.cpp:750-905` | Three weighted looks put a double zero at ±100 Hz. Noise is the middle two of six side channels. Switches to the selective filter only when a neighbour is strong | Selectivity chosen by evidence |
| Legacy FT8/FT4, `src/legacy/ftx.cpp:684-790` | After decoding, fits and subtracts at most **two** signals with one constant complex gain each, then searches once more | Decode-and-subtract for known formats. See §7.3 for the published version |
| Legacy LF time, `src/legacy/lf_time.cpp:372-470` | 2nd and 90th or 95th percentiles for levels, triangular smoothing over 3 blocks, narrow frequency grid | Regression adds 559 and 573.4 Hz interferers to a 1,003.7 Hz carrier. No WSPR-specific interference step was found |
| Noise source, `src/background_noise.cpp` | White Gaussian noise only | The standard noise generator cannot exercise coloured, impulsive or line interference |

## 6. Earlier notes: conclusions and conflicts

### 6.1 Over-the-horizon radar (Fable-5.2, with its review)

`_ref/algorithms-matrixModem/Fable-5.2/othr-and-interference-tolerance.md`.
Simulated coherent radars, 0 to 60 dB above passband noise, 0.4 s dwells. The
better of two chains lost at most 1.8 dB. Cost with no radar was 0.0 to 0.4 dB.
Radars with random sweep phase lost 2.7, 3.1, 5.7, 10.8 and 23 dB at 10, 20,
30, 40 and 60 dB `[simulated]`. Its key points for a general filter:

- Excise **before** the symbol transform, on a longer and better-windowed
  analysis (4,096-point Blackman–Harris, 1.28 s, 75% overlap).
- **No single chain suits all.** Applying line excision to a 10 Hz comb cost
  4.7 dB where gating alone cost 1.8 (`fsk-design-study.md:903-908`).
- It names steady carriers the easy case but did not simulate one.
- Its review sets testable limits: ≤0.1 dB loss with no interference, and
  bounded influence of any one cell (items 7, 9, 10).

### 6.2 The other notes

- `fsk-fhss-interference.md` and Opus-5.5 note 06 and Sol-6.2
  `observer-and-interference.md` mostly concern interference *caused to*
  others and detection by observers. One transferable result: fixed lines
  accumulate while keyed hopping flattens a long-term spectrum. That is the
  basis for telling them apart by averaging. Sol-6.2 also asks that false
  alarms be calibrated on held-out local noise.
- `fsk-presence-calibration.md` supplies the finalist check in §5. It is a
  rejection test with a white-noise reference.
- Opus-5.5 note 02: HF impulsiveness V_d of 4 to 11 dB in 0.25 to 3 kHz.
  Below 9 kHz, blanking 25 to 35% of samples gained about 20 dB
  `[operator report, second-hand]`. It treats clipping or blanking before
  4-bit coding as part of the detector.
- Opus-5.5 note 07: 4-bit input costs 0.05 to 0.09 dB only when noise
  dominates. Strong interferers must go first `[derived]`.

### 6.3 Contradictions among them

1. **Clip or not?** Note 02 recommends clipping before low-bit coding. The
   radar note finds a limiter the wrong front end (>30 dB loss at 60 dB). Both
   can hold: rare short impulses against 7 to 35% duty. The choice depends on
   duty, which must be measured.
2. **Long analysis or short?** The radar note's 1.28 s frames suit lines fixed
   in the analysed frame. After Doppler correction at 17 Hz/s a fixed RF line
   moves 22 Hz, about 28 bins, in that time `[derived]`. The 64 ms frames used
   in the field see 0.07 bin of motion. Long frames would suit
   *uncorrected* audio, where the line stands still between dial steps.
3. **Safe for tones of what length?** The excision rule zeroes bins whose
   *median* is high over 38 s. A 1.28 s tone on a fresh position is safe. A
   below-9 kHz hold is not. Neither note tests this.

### 6.4 Precision

`Sol-6.2/mfsk-alternatives-practice-and-computation.md:172-180` gives losses
when a narrow interferer is coded together with the signal `[simulated]`:

| Interferer to noise | 0 dB | 10 dB | 20 dB | 30 dB | 40 dB |
| --- | ---: | ---: | ---: | ---: | ---: |
| NVFP4 | 0.08 | 0.47 | 3.4 | 10.2 | 20.0 |
| INT4 | 0.06 | 0.21 | 1.3 | 6.3 | 15.0 |
| INT8 | 0.00 | 0.00 | 0.00 | 0.04 | 0.40 |

The ratio is total interferer power to total noise power in the sampled band
(`_appraisal/algorithms-matrixModem/coherence-limits/literature-checks/quantization_losses.py:72-84`).
The JO-97 line, at about 0 dB on that scale, sits in the first column. So
precision is not the explanation for that failure. A line 20 to 30 dB stronger would make it one
for 4-bit input, and hardly for INT8 `[review inference]`.

Leakage is a separate limit that no precision repairs. With 16 ms rectangular
looks a line's sidelobes equal the noise 500 Hz away at 46 dB-Hz and 1,000 Hz
away at 52 dB-Hz `[derived]`. Field lines so far are 9 dB or more below that.

## 7. Intended signals of others in a 1 to 5 kHz passband

### 7.1 Two structures decide what a filter sees

Every signal here is either *line-like* (energy stays put for many frames) or
*event-like* (energy comes, goes or moves). A slow average finds the first and
misses the second. Matrix tones are event-like at 16 ms to 1.28 s and become
line-like in long-hold profiles `[review inference]`.

### 7.2 Catalogue

| Signal | Tones, rate, spacing | Width | Time structure | Closeness to Matrix |
| --- | --- | --- | --- | --- |
| Morse (CW) | One carrier, on-off | 3 to 5 × the keying rate: 100 Hz at 25 words/min on a fading path `[standard]` [R1] | Dots 92 to 30 ms at 13 to 40 words/min `[derived]`, dashes three times as long | Dots at 18.75 words/min last 64 ms, a 15.625 Bd tone. But the frequency repeats |
| SSB voice | Voice harmonics | 2.7 kHz `[standard]` [R1] | Active 27.6% of the time counted without hangover. Table value 38.5% with it, mean spurt 1.0 s, pause 1.6 s `[standard, from measured speech in three languages]` [R2] | None in structure. It covers the whole band and pauses, so an average under-reads it |
| FT8 | 8 tones, 6.25 Bd, 6.25 Hz [R3] | about 50 Hz `[derived]` | 79 symbols, 12.64 s, 15 s cycle | **Same rate as the 6.25 Bd profile.** Spacing 5 times finer |
| FT4 | 4 tones, 20.83 Bd and Hz [R3] | about 83 Hz `[derived]` | 105 symbols, 5.04 s, 7.5 s cycle | Between 15.625 and 31.25 |
| JT65, JT9, JT4 | Symbols 0.3715, 0.576, 0.2286 s [R3] | 175, 16, 17.5 Hz (narrowest JT4) `[derived]` | About a minute | JT65 is within 14% of 3.125 Bd |
| MFSK16 | 16 tones, 15.625 Bd and Hz [R4] | 316 Hz `[documentation]` | Continuous. Starts with 8 symbols on the lowest tone | **Rate and spacing both match Matrix values** |
| Olivia 32/1000 | 32 tones, 31.25 Bd and Hz [R5] | 1,000 Hz | Continuous overs | **Same count and spacing as a 32-position, 31.25 Hz Matrix grid.** Rate also a Matrix rate |
| PSK31 | One carrier, 31.25 Bd phase reversals [R6] | tens of Hz | Idle is two steady tones 31.25 Hz apart, distortion products near ±45 Hz about 36 dB down `[documentation]` | **Idle spacing equals a Matrix spacing** |
| RTTY | 2 tones, 45.45 Bd, 170 Hz `[from memory, unverified]` | about 250 Hz `[derived with R1]` | Continuous. Idles on one tone | Far from any Matrix value |
| AM broadcast | Steady carrier, symmetric sidebands | 8 kHz for 4 kHz audio `[standard]` [R1] | Continuous for hours | A line, plus programme noise |
| Satellite beacons | RS-44: Morse at 435.605 MHz, identifying about every 10 s, just below its 435.610 to 435.670 MHz downlink [R7]. Others send 1,200 bit/s BPSK | CW as above. BPSK about 2.4 kHz | Periodic | The identifier repeats. The BPSK fills an SSB channel like noise |
| CODAR and other radar | See the [radar note](../../../algorithms-matrixModem/Fable-5.2/othr-and-interference-tolerance.md) | wider than the channel | 1 to 100 sweeps/s | Combs at the sweep rate |

### 7.3 Level and number

**One FT8 station can equal the JO-97 line.** FT8 reports use a 2,500 Hz
reference [R3]. The line's 33 to 37 dB-Hz is −0.7 to +3.4 dB there
`[derived]`. In this repository's own 7.074 MHz captures 55 bursts were
resolved in 48 s `[measured]`. The search found counts near 50 per 15 s on 20
and 40 m, but only as `[operator report]`. The protocol paper itself says
dozens can share a few kilohertz [R3]. It found no measured distribution.

**FT8 defeats slow averaging.** A station is off half the time, and each tone
moves within 50 Hz. In 31.25 Hz bins its energy looks like a bump two bins
wide lasting 12.64 s. A past-only estimate with two seconds of memory lags its
start and then its end `[review inference]`.

**Decode-and-subtract works for known formats.** WSJT-X rebuilds each decoded
signal, estimates a *time-varying* complex gain by low-pass filtering, then
subtracts. Its authors report often recovering two or three signals at nearly
one frequency [R3] `[documentation]`. The repository's version uses one
constant gain, so it should leave more residue on fading paths
`[review inference]`.

### 7.4 What could fool a filter keyed on "not our rate or spacing"

| Test | Fooled by | Would wrongly reject |
| --- | --- | --- |
| Keep energy at Matrix *spacing* | Olivia 32/1000, MFSK16, idle PSK31 | SO-131's moving tones |
| Keep energy at Matrix *rate* | FT8, MFSK16, Olivia, PSK31, Morse near 19 words/min | Tones cut by fades |
| Reject energy that stays | Nothing listed that is dangerous | Long-hold and below-9 kHz tones, consecutive repeats |
| Reject energy that slides | – | SO-131, uncorrected Doppler |
| Reject whatever is bright | – | A strong wanted signal. The 40 dB burst rule already carries an exemption for this |

`[review inference]`. No single test is safe. All of them err less when they
*weight* rather than delete, a point the JO-97 note also makes.

## 8. What the evidence favours and rules out

All `[review inference]`, conditional on this small set. Better methods may
well exist, and nothing here has been shown to work automatically on live
input.

**Favoured by the evidence**

- Estimating persistence from *earlier* input, once per stream, before the
  score. It worked in the one causal test.
- Keeping two frames of reference. Lines fixed in audio, fixed at RF and
  carried by the spacecraft each stand still in a different one. The records
  contain the first two.
- A gate that leaves clean input alone. Ungated normalisation has a measured
  loss here.
- A treatment that reaches the profiles now excluded, or evidence that a given
  profile does not need one.
- Building on what exists. `SatelliteFloor` is gated, causal and has decoded
  real audio that otherwise failed.
- Reporting what was removed, so quiet and masked slots can be told apart.

**Not supported**

- Frame energy normalisation alone. It failed on JO-97.
- One fixed chain for lines, combs, impulses and voice.
- Blaming low precision for the field failures. They ran in FP32.
- Counting the JO-97 gain as sensitivity in decibels.

**Cheapest missing test.** Replay the JO-97 audio with the existing six-window
`SatelliteFloor` path enabled. It would show whether the first problem is the
algorithm or merely its eligibility rule.

## 9. What this review does not establish

- It ran nothing. All statements about code are from reading, and a field
  binary may differ from the tree.
- It does not show that `SatelliteFloor` would have decoded JO-97.
- The variance illustration in §3.1 is not a prediction of loss.
- It gives no occurrence rate for any signal in §7. Levels come from two
  derived figures and a few captures.
- It identifies no interference source.
- The GPU and Vulkan routes were not read line by line. The documentation says
  strong-interference batches on the diffuse route return to the CPU.

## 10. Searches not run

All eight permitted searches were used. Not searched: RTTY practice, CODAR
(covered in the repository), broadcast carrier spacing and offset, voice
spectra and harmonic structure, SSTV, VARA, packet and other wide data modes,
measured Morse speed distributions, JO-97 and TO-108 beacons. Three searches
were thin: FT8 counts returned only operator accounts, HF occupancy returned
ITU method reports but no clear-channel probabilities, and the speech search
returned activity but no spectrum. That does not mean the data do not exist.

## 11. Sources

| Ref | Source | Read |
| --- | --- | --- |
| R1 | ITU-R, [Recommendation SM.1138-3](https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1138-3-201910-I!!PDF-E.pdf), Determination of necessary bandwidths, 10/2019 | opened, tables for Morse, telephony, sound broadcasting, telegraphy |
| R2 | ITU-T, [Recommendation P.59](https://www.cs.columbia.edu/%7Eandreaf/new/documents/other/T-REC-P.59-199303.pdf), Artificial conversational speech, 03/1993, §2 and Table 1 | opened (university copy) |
| R3 | S. Franke, B. Somerville, J. Taylor, [The FT4 and FT8 Communication Protocols](https://downloads.hamradiodeluxe.com/FT4_FT8_QEX.pdf), QEX, July/August 2020, Table 4 and §6 | opened (hosted copy) |
| R4 | [MFSK16 specification](https://www.arrl.org/mfsk-spec), ARRL | opened |
| R5 | [Olivia](https://www.arrl.org/olivia), ARRL, and [Olivia MFSK](https://en.wikipedia.org/wiki/Olivia_MFSK) | search extract only |
| R6 | P. Martinez, [PSK31: A new radio-teletype mode with a traditional philosophy](https://det.bi.ehu.es/jtpjatae/pdf/p31g3plx.pdf), text dated November 1998 | opened |
| R7 | [RS-44](https://www.amsat.org/two-way-satellites/rs-44/), AMSAT | opened |

## 12. Sources named but not opened

- [WSJT-X 2.7 User Guide](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.html):
  opened, but the protocol table lay beyond the part read. Symbol lengths come
  from R3 instead.
- [ITU-R SM.2256-2](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-SM.2256-2-2026-PDF-E.pdf),
  Spectrum occupancy measurements and evaluation, 06/2026.
- [Occupancy measurements across the entire HF spectrum](https://ui.adsabs.harvard.edu/abs/1983pafs.agarR....G/abstract),
  1983: a lead for occupancy by service and threshold.
- Harris paper on wideband HF availability,
  [Furman](https://sites.bc.edu/wp-content/uploads/sites/196/2015/05/130-Furman-Paper.pdf).
- [KD2BD Pacsat modem](https://www.amsat.org/amsat/articles/kd2bd/Pacsat_Modem):
  1,200 bit/s satellite BPSK, search extract only.

## 13. Contradictions and doubts

**With the research brief**

1. The brief says each row is scaled by its own variance. The code centres
   each row, then divides the total by the root of the summed variances (§3.1).
   This is what lets one bright row dominate.
2. The brief says some routes scale each look to unit power. Every coded MFSK
   look is scaled. The brief's inference, that a strong interferer lowers the
   gain of the wanted tone, is true but harmless alone when steady, because
   noise and divisor fall equally.
3. The brief says JO-97 decoded only after whitening *and* retuning. In the
   paired study retuning was the same in all runs, and removing one line was
   enough.
4. The brief gives TO-108 as 0/6 to 6/6. The companion 0/4 to 1/4 is omitted.
5. The brief says a narrower search took RS-44 to four words. It also needed
   the missing lead-in, and no word appeared before the 406.25 Hz retune.
6. "Without which the standard decoder cannot receive" is fair for the
   configuration flown on JO-97. It is not yet shown for the receiver with
   its own satellite estimate active, which did decode one difficult RS-44
   recording.

**Between documents and code**

7. `docs/matrix-modem.md:3149-3154` describes per-look scaling under
   hopping tolerance only. The code applies it to all coded MFSK.
8. `interference.md` says existing processing stayed enabled. The cutoffs show
   the relevant part was not eligible (§3.2).
9. `docs/matrix-satellite.md:2050-2063` states the estimate's eligibility
   correctly (long, noncoherent, non-hopping, ≥20 looks, six windows). But the
   JO-97 section at l.2213-2225 says the ordinary receiver missed DATA without
   saying that this profile fell outside that eligibility.

**Within the evidence**

10. The JO-97 line level differs by about 4 dB between two measurements of one
    recording (§4.1). A direct line-width measurement would settle it.
11. "Clip first" and "a limiter is the wrong front end" are both on record
    (§6.3). They describe different duty cycles.

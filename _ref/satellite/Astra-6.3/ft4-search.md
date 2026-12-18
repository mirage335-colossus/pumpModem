# Searching for FT4 with one tunable SSB receiver

**A complete search must name its limits.** A receiver can systematically visit every tile of a finite band, and software can test every declared signal hypothesis on every preserved interval. Those are different from observing every transmission. A single burst on an unobserved frequency leaves exactly the same samples as silence. More computing time, a finer orbit or a better decoder cannot recover it.

This chapter defines a search that can report **which opportunities were actually covered**. It uses ordinary real audio from one SSB radio. No IF stream, complex RF recording, second receiver or transmitter is assumed. The [field procedure](single-radio-recovery.md) relates a detection to the orbit and the next contact. [Waveform details](ft4-signals.md) and [reported operating practice](ft4-satellite-evidence.md) explain where a search might start.

## Build the RF search interval

Use an RF reference such as the signal's **nominal spectral center at the satellite output**. For an FT4 tone index zero at $f_0$, the four ideal tone centers average $f_0+31.25$ Hz. An audio program may report $f_0$ instead. Translate each edge, including the sign of the radio and any converter. Write the nominal satellite interval as $[F_1,F_2]$. Allow the candidate orbit-specific downlink Doppler, translated channel error, transmitter behavior, receiver error and model uncertainty. Do not expand for an uplink term twice if $[F_1,F_2]$ already describes the **whole actual output band**.

* If the **entire output** could be active, search the union of its shifted intervals. A trial single-leg speed bound $V$ contributes roughly $\pm F_2 V/c$. At 435.670 MHz and 7.6 km/s that is about ±11.0 kHz. A 60 kHz band can then occupy an 82.1 kHz envelope before other margins. A particular orbit can require less, and this trial speed is not an upper bound for all orbits.
* If looking for a nominal **uplink** channel or known caller, propagate the full [two-leg equation](signal-model.md#keep-the-three-events-separate). A fixed ground uplink and a sender compensating its own upgoing path give different trajectories inside the translated band. Reject paths inconsistent with the working filter, including its uncertain edge. Keep an unknown tuning history as a separate possibility.
* With a credible orbit ensemble compute a union of forecast RF intervals **per slot**. Also schedule some visits outside it if the prior could be wrong. Include uncertain translator offsets and oscillator excursions. Assign direct beacons their own bands and masks. A beacon can lie outside the relay passband.

For example, [AMSAT's RS-44 description](https://www.amsat.org/two-way-satellites/rs-44/) gives 435.610–435.670 MHz output and 435.605 MHz CW. [One 2026 account](https://ericaslab.dev/post/ft4_on_sats/) describes FT4 around **435.612 MHz in the downlink passband**. That is a useful search clue with uncertainty, not a permanent frequency assignment or a receiver dial to hold throughout the pass. The [2020 experiment](https://edge.flexradio.com/www/uploads/20200818232601/The-AMSAT-Journal-May-June-2020-FT4.pdf) specifies its own 3 kHz region relative to a receive passband. Label whose receiver and which leg before interpreting an edge on an inverting transponder. Keep a full-band fallback. These are listening examples only.

## Derive the tiles from the actual audio path

Measure a contiguous usable audio interval $[a,b]$ on the selected sideband, including all radio and computer filters. Define $B=b-a$, center $m=(a+b)/2$, emission width allowance $W$, per-edge guard $G$, and full-frame duration $T$. The admissible magnitude of the center offset at each instant is

$$
A=(B-W)/2-G.
$$

A center chosen for a dwell at RF $F$ calls for USB dial $F-m$, or LSB dial $F+m$, with the actual calibration applied. A convenient nominal example is USB audio 300–2700 Hz with center 1500 Hz. A proposed absolute center 435,616,000 Hz would then use a 435,614,500 Hz dial. This is arithmetic for a given instant. Inverting tone order may need the opposite software sense. [IC-7100 measurements](ic-7100.md#audio-paths-and-their-limits) do not certify those flat edges on a particular unit.

Let $E$ be an additional bounded error in the center prediction during the dwell, $V_f$ a bound on **relative** center slew in Hz/s throughout it, and $J$ the uncertainty in the time of the frame midpoint. For a fixed dial evaluated at that midpoint, a sufficient spacing for intersecting possible **midpoint frequencies** without gaps is

$$
S\le 2[A-E-V_f(T/2+J)] .
$$

This follows by budgeting half a tile of mismatch plus maximum travel. If using a midpoint slope instead of a bound over the whole interval, add $\tfrac12\max|\ddot f|(T/2+J)^2$ to the error budget. For a nonmonotone path check interior extrema and actual filter margins. If the right side is zero or negative, no fixed-dial lattice has the stated guarantee. Options include slower parts of the pass, a shorter feature, a wider qualified filter or a proven radio tracking trajectory. Correcting audio after it leaves the filter cannot restore lost tones.

**Illustrative FT4 plan.** Let $B=2400$ Hz, $W=100$ Hz (a chosen allowance above the nominal 83.3 Hz scale), $G=100$ Hz, $E=80$ Hz, $T=5.04$ s, $J=0.10$ s, $V_f=60$ Hz/s. Then $A=1050$ Hz and the half-width left for grid mismatch is 812.8 Hz. Choose 1600 Hz spacing. To cover an interval of width $L$ use $\lceil L/S\rceil$ centers equally spaced by $S$ and symmetric around the interval midpoint, including the small end overhang. An 82.1 kHz interval needs 52 centers. At one slot per center a sweep takes 390 s. Recompute for larger offset bounds, uncertain timing or steeper passes. An uncalibrated 0.5 ppm term alone is about 218 Hz here. The 80 Hz assumption requires evidence.

For FT8 the corresponding frame is 12.64 s. Even with the same generous 100 Hz width allowance, all other assumptions unchanged, the grid mismatch budget falls to 584.8 Hz, allowing 1169.6 Hz steps. At 160 Hz/s the computed mismatch budget becomes negative. Long integration and narrower tones can make a nominally more sensitive mode harder to capture. See [Doppler scales](signal-model.md#what-moves-quickly-and-where).

## Schedule time as well as frequency

Define a valid receive segment only after the new dial is applied, the radio has settled and buffered samples from the old setting are excluded. A slot is not automatically valid. At FT4 nominal timing the first sync is around +0.5 s, the preceding ramp starts around +0.452 s and the waveform ends around +5.492 s. The nominal gap is 2.46 s. If each edge has ±0.36 s uncertainty, only 1.74 s remains between possible frames. Include command queue delay, control granularity, tuning steps, AGC and filter tails. Tune during the previous gap. Waiting for the slot boundary leaves only 92 ms before the earliest start in this example. If measured settling exceeds the budget, hold the dial over extra slots and log the sacrificed ones.

A finite survey can be generated without knowing whether a sender exists. For $N$ tiles index complete opportunities by integer UTC slot $k$ counted from a preserved epoch. Use one of the following schedules and record the actual center.

| Policy | Tile or action | Consequence |
|---|---|---|
| Plain sweep | $k\bmod N$ | Efficient for a continuous source, susceptible to repeated misses |
| Rotating sweep | $(k+\lfloor k/N\rfloor)\bmod N$ | Every sweep visits all tiles and changes which slot phase sees each one |
| Complete recurrence test | Hold each tile for $P$ valid consecutive slots before moving | Covers each phase of a persistent period-$P$ source in $NP$ usable slots under the fixed-tile assumptions |
| Track a favored region | Add a predicted shift to the chosen satellite-frame tile at the next frame midpoint | Improves dwell on a drifting channel if the geometry is credible |
| Follow a candidate | Keep its predicted center in-band for the next plausible replies, while allocating later visits to alternatives | Builds a track and reduces coverage elsewhere |

For a stationary tile and a transmitter sending every $P$ slots in one unknown phase, a plain sweep visits a given tile in only $P/\gcd(N,P)$ of those phases. If the tile number and transmitter phase disagree modulo $\gcd(N,P)$ the receiver can miss forever. Even FT4 alternating-slot traffic is enough to produce this failure with even $N$. A rotating sweep can help, but verify actual phase coverage over the finite pass. The consecutive-hold construction for $N=52,P=4$ costs **26 minutes** before extra dead time. A pass may be shorter. If only a maximum inter-burst separation is known, require a run long enough to contain a full possible burst after the worst wait, including both timing margins. No such guarantee follows when traffic can stop.

For an unslotted burst of duration $T$ with start uniformly distributed modulo revisit cycle $C$, one valid dwell of duration $R$ per cycle gives a chance $\min(1,(R+T-2L_o)/C)$ of at least $L_o$ contiguous seconds of overlap, for $0<L_o\le\min(R,T)$ and isolated dwells. This follows by measuring the allowable burst-start interval $[L_o-T,R-L_o]$ modulo $C$. Full capture requires $R\ge T$ and then gives $(R-T)/C$ for separated dwells. For a clocked source enumerate the real slot phases instead. The formula $1-(1-p)^m$ requires independent attempts, which a regular scan, fading or repeated schedule may violate. [Blind rendezvous theory](https://arxiv.org/abs/1401.7313) studies peers following designed channel sequences. Its guarantees do not extend to an arbitrary silent or sporadic source.

### A reproducible coverage test

Represent a hypothesis by object, orbit revision, source class, band, polarity, frequency trajectory, burst start interval, possible recurrence and mode. A radio action is a single settled interval and its signed frequency response. For each pairing ask whether the entire required set of samples fits. To bound all start times in one cell, include the earliest start and latest end and extrema of the corresponding trajectory family. With discrete sampling bound interpolation error using slew or curvature. Mark unresolved boundaries as partial.

```text
for every UTC interval in the search horizon:
    enumerate admissible single-dial actions and lost time from the previous action
    for each action identify fully observable paths, partial paths and exclusions
    prefer uncovered recurrence phases and paths that separate surviving orbits
    reserve a stated fraction of visits for low-ranked alternatives
    choose at most one action, then replace the plan with actual radio and sample logs
    schedule decoding of every valid slot and every supported mode that fits
    retain valid misses, unobserved cases, candidate matches and deferred computations
```

For a small reference problem introduce one binary choice per action, forbid overlapping actions including incompatible retune gaps, and require at least one covered transmitted instance for every claimed path and phase. This is a finite coverage feasibility test. If infeasible maximize documented weighted coverage and list the uncovered cells. For large searches use greedy scheduling or dynamic programming and compare with a solved small case. A greedy policy does not prove maximum coverage. Report separately elapsed time, actual valid audio, RF × time visited, full opportunities per path and phase, observations decoded, unresolved backlog and paths that had no scheduled transmission.

## Exhaustive processing of the audio that arrived

This is a possible native implementation. The receiver stores ordinary mono audio. A complex analytic representation computed **from that audio** permits signed digital mixing and reversal of the in-band spectrum. It adds no RF bandwidth. Use [the FT4 and FT8 layouts](ft4-signals.md#synchronization-and-frequency-convention), measured timing and a versioned resampler with known delay.

1. **Define a finite bank.** Specify UTC start uncertainty, lowest tone or center convention, base RF and actual VFO history, sign, frequency, slope, curvature, clock scale, allowed steps, overlap, detection statistic and the exact boundary treatment. Cover uncertain starts that cross a file boundary with the original continuous samples. Never splice across a retune gap. Try a weaker classification for missing sync blocks and label partial data.
2. **Remove a trial phase continuously.** For elapsed time $u$ from a fixed reference and predicted $f=f_c+gu+au^2/2$, mix by $\exp[-2\pi i(\Delta f u+gu^2/2+au^3/6)]$ to translate to the chosen reference. For an SGP4 trajectory integrate the sampled predicted frequency or use phase differences from delays. Preserve the phase accumulator across batches. For reversed audio reflect about a known audio center by conjugating complex baseband and translating back. Prevent images or folded out-of-band noise. Keep the exact inverse map to the original dial.
3. **Find the sync pattern.** For each time, rate, curvature and sense try the offset bank with an FFT or a direct reference correlation. Sum the four FT4 sync-block powers when relative phase is unknown. Neighboring unknown tones affect GFSK boundaries. Test appropriate boundary alternatives, discard affected samples or integrate over nuisance symbols. Model a suspected CAT jump only with evidence for its time and plausible size. Retain secondary peaks and collisions.
4. **Decode and check.** Use a mode-correct demodulator, FEC and CRC. Retain which priors, candidate calls or a priori decoding options were used. Independently rerun without such hints, confirm the symbol sequence against the observation and cluster overlapping trial hits on the same physical burst. A visible text message is not a separate observation for every successful grid point.
5. **Refine.** For a verified codeword generate its shaped replica. Fit time, frequency at a named reference instant, slope and, if supported, curvature and scale using full matched residuals. Eliminate complex gain per coherent segment. Inspect ambiguity peaks, phase breaks, fit covariance and bias from estimating on selected peaks. Keep the uncertainty from trial spacing until refined. Compare the next burst on the predicted path before merging observations across calls or passes.

### How fine is fine enough?

With rectangular integration time $T_c$, a pure tone mismatch $\delta f$ has power response $[\sin(\pi\delta fT_c)/(\pi\delta fT_c)]^2$. A rate mismatch gives edge phase $\pi|\delta g|T_c^2/4$ about the midpoint. For a constant second derivative error the edge phase is $\pi|\delta a|T_c^3/24$. Sum the possible phase costs if several terms are uncertain. At $T_c=5.04$ s a one-radian edge budget **for rate alone** gives a full grid step of about 0.100 Hz/s. At 0.192 s each sync block is less sensitive, but the **relative frequency displacement between blocks** still matters. Timing and modulation losses need the actual ambiguity function. A successful decode over several adjacent rate bins offers little discrimination among them.

A worked **finite test domain** has 1001 center offsets from −1000 to +1000 Hz by 2 Hz, 241 slopes from −60 to +60 Hz/s by 0.5 Hz/s, nine curvatures from −2 to +2 Hz/s² by 0.5 Hz/s², 61 starts within ±0.36 s by 12 ms and two senses. This is **264,882,618** nominal combinations per slot before physical exclusions. At fixed reference time and $|u|\le2.52$ s the nearest parameters can still miss by $1+0.25|u|+0.125u^2$, or 2.424 Hz, before timing and waveform mismatch. Expand the time bound when starts shift. The grid is a cost example for a coarse sync detector. It is not proven adequate for a whole-frame coherent detector, nor does it cover larger rates or clock errors.

A slower exhaustive reference can evaluate all cells and store their maxima by tile. Fast implementations can share FFTs, shifted sync spectra, coherent segments and SGP4 tracks. Keep full numerical coverage separate from statistical candidate pruning. A top-$K$ list, triggered fine search or decoder with internal candidate limits is selective. Compare any shortcut against the small exhaustive reference at cell edges, weak signals, strong adjacent carriers, rapid slew and collisions. State the fraction of reference candidates lost. Buffer and replay deferred work with original UTC. Mark dropped slots explicitly. Before using an online result for the next tuning decision, measure capture-to-decision latency and the cost of failed searches on the actual native system.

[Geiger, Soudan and Vogel](https://www.spsc.tugraz.at/system/files/geigeretal_detectionprobabilities.pdf) analyze competing peaks in a parallel delay/Doppler search. [Costa et al.](https://www.mdpi.com/1424-8220/19/14/3177) study a triggered two-stage GPS search. Their known spreading codes, noise models and decision rules differ from FT4. Their results motivate testing the full selection pipeline, rather than importing a GPS threshold.

For a unit-mean exponential noise-only power statistic (one normalized complex correlation with proper complex white Gaussian noise of known variance), $P_{\rm FA}\le M e^{-\eta}$ by a union bound over $M$ tests. Even dependent trials obey that bound if each marginal model is correct. In the example $\eta\approx24.0$ would bound the chance of one such exceedance by 0.01 **per slot**. The sum of four independent normalized powers has a different tail, $e^{-\eta}\sum_{j=0}^3\eta^j/j!$. Estimated noise, impulsive interference and reused samples change the assumptions. A CRC-14 is not a calibrated false-alarm probability for a search over millions of related hypotheses. Measure false decodes, false satellite assignments and false promotions over the full listening horizon on noise, terrestrial activity, competing satellites and intentionally mismatched replays. Record exact exposure and correlation blocks.

## An audio check with a native FT4 decoder

[Fixed test-vector calculation](calculations/ft4_audio.cpp) · [all emitted decode rows](calculations/ft4_audio.txt)

This is a small executable test of the **audio correction step**. It never uses the radio, RF IQ or a live signal. The [Debian 13 WSJT-X package](https://packages.debian.org/trixie/wsjtx) supplied `ft4code` and `jt9`, version `2.7.0+repack-1` amd64, package SHA-256 `26ae12b03ab30b37a5a25f3f2a19cb97742ae901748c05771145daefceccbf32`. The installed executable's help identified `--ft4` (short option `-5`). The unrelated `-4` selects JT4 in this build. The calculations use the [QEX specification](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) and the pulse conventions illustrated by [WSJT-X waveform generation](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/ft4/gen_ft4wave.f90) and [GFSK pulse](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/ft2/gfsk_pulse.f90). The linked source revision is a specification cross-check. The installed executable version above identifies the actual test.

The calculator takes the 105 printed tones of one known test message, generates 12 kHz real audio, inserts a complete frame starting at +0.452 s with both possible tone senses in separate trials, and includes a third noise-only control. Each has 72,576 samples. The nominal center is 1500 Hz. Simulated motion relative to the frame midpoint is $-39.7u+0.175u^2$ Hz. The signal amplitude uses a nominal −8 dB ratio in 2500 Hz against prefilter white Gaussian noise. A fixed random seed and the **same noise** are used across variants. A Hann-windowed 193-tap bandpass approximates 300–2700 Hz before rounding. A centered windowed Hilbert filter makes the analytic signal. The assumptions exclude timing uncertainty, sample drift, distortion, dropped blocks and fading.

For each input test two senses and 25 linear-rate trials (−80 to +80 Hz/s by 10, plus the remaining integer rates from −44 to −36). No curvature correction is applied. Each processed vector is quantized to 16-bit mono WAV. Run the decoder separately, without the known callsign as a decoding hint. Synthetic filename times identify trials only.

| Input | Correct-order rate trials yielding the full injected message, Hz/s | Wrong-sense hits |
|---|---|---:|
| Normal | −42, −40, −39, −38, −37, −36 | 0 |
| Reversed | −44, −43, −42, −40, −39, −38, −37, −36 | 0 |
| Noise only | None in either sense | 0 |

All 150 attempts reached the decoder's completion marker. Neither signal decoded on the uncorrected branch. Several corrected versions of **one burst** yielded the same text, and a missing interior rate (−41) cautions against assuming a smooth decoder success boundary. Reported SNR ranged from −21 to −19 dB despite the specified input scaling. The estimator sees band-limited, transformed noise and a particular waveform. The discrepancy remains uncalibrated. Do not use these readings as an absolute signal-level test. These 14 rows represent two deterministic signal cases, not 14 independent detections. One noise realization supplies no useful tail guarantee. This small bank does not exercise the large acquisition grid above.

### Change only the decoder search limits

A check on the unexpectedly low reported SNR found a practical difference. Running the **identical 150 WAVs** with `-L 400 -H 2600` added to the decoder command kept the searched range inside the nominal 300–2700 Hz audio filter. [The second transcript](calculations/ft4_audio_limits.txt) has 17 successful trial rows. All nine integer rates from −44 to −36 decoded in the normal case, and −43 through −36 decoded in the reversed case. The decoder now reported **−9 to −8 dB**. There were still no wrong-sense, zero-rate or noise-only hits. In particular, on the identical `000000_100008.wav` (normal order, −40 Hz/s trial), the same message at 1469 Hz changed from −20 to −8 dB.

The [candidate code](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/ft4/getcandidates4.f90) uses a spectral baseline over a selected frequency region, and the [decoder](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/ft4_decode.f90) derives reported SNR from candidate strength. That is a plausible mechanism for sensitivity to passband limits. The two runs establish a configuration effect in the tested binary. They do not isolate every internal cause, validate a hardware calibration or justify blindly narrowing the search. Restricting the decoder can discard real edge signals. Set limits for the **usable spectrum after correction**, overlap neighboring RF tiles as needed and log the effective searched range. Neither run measures 14 or 17 independent signals.

### Reproduction

With a matching local WSJT-X build and g++ (tested with 14.2.0), start a Bash shell in this study's `calculations` directory. Use an empty temporary directory for the decoder's working files. The WAVs and executable can be discarded after comparison. If `ft4code` uses a different table format, inspect its output before adapting the extraction.

```bash
set -eo pipefail
export OMP_NUM_THREADS=1 LC_ALL=C
source_dir="$PWD"
work="$(mktemp -d)"
cd "$work"
g++ -std=c++20 -O2 -Wall -Wextra -pedantic "$source_dir/ft4_audio.cpp" -o fixture
ft4code 'CQ K1ABC FN42' | tail -1 | ./fixture > trials.txt
test "$(wc -l < trials.txt)" -eq 150
run_ft4_trials() {
  while read -r id sig sense rate; do
    output=$(jt9 --ft4 "$@" -d 3 -w 0 -m 1 "000000_$((100000+id/60*100+id%60)).wav")
    echo "$output" | grep -q '<DecodeFinished>'
    echo "$output" | awk -v s="$sig" -v a="$sense" -v r="$rate" \
      '!/DecodeFinished/ && NF {print s,a,r,$2,$3,$4,$5,$6,$7,$8}'
  done < trials.txt
}
run_ft4_trials > results.txt
run_ft4_trials -L 400 -H 2600 > limited.txt
diff -u "$source_dir/ft4_audio.txt" results.txt
diff -u "$source_dir/ft4_audio_limits.txt" limited.txt
```

The first three columns are injected order (zero for noise), trial order and trial rate in Hz/s. The rest retain displayed SNR, DT, audio frequency, mode marker and the three message tokens. This compact extraction is specific to this fixture. It is unsuitable as a general decoder output parser. Decoder versions, numerical libraries and display rounding can change results. Process launches here are an offline comparison against an installed tool. The proposed operating search would need native ownership of samples and bounded work, not one new process per trial.

# HF interference families: what automatic rejection can and cannot infer

28 December 2026 · literature follow-up · Matrix Modem FSK

This note supplements the [mitigation survey](Terra-6.1/02-mitigation-literature.md), [physical phenomena](Terra-6.1/01-phenomena.md), and [measurement evidence](Terra-6.1/07-measurement-evidence.md). It focuses on the requested swept whistles, mains-related harmonic/comb interference, lightning, impulsive noise, and ignition pulses. The cited evidence establishes plausible morphologies and some mitigation precedents; it does not qualify an automatic Matrix filter or provide a transferable weak-FSK sensitivity result.

## Evidence and transfer limits

* **HF background is mixed and time varying.** The current [ITU-R P.372-18 (September 2026)](https://www.itu.int/rec/R-REC-P.372-18-202609-I) is the current recommendation and source for environmental radio-noise models. The directly inspectable [P.372-17 text](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.372-17-202408-I%21%21PDF-E.pdf) states that lightning atmospheric noise is generally non-Gaussian and treats its amplitude probability distribution separately from mean power. Its reference antenna, geography/time averaging and bandwidth matter; an average noise curve is not an event waveform or per-capture classifier. Witvliet et al., [“Separation of Ambient Radio Noise and Radio Signals Received via Ionospheric Propagation”](https://research.utwente.nl/en/publications/separation-of-ambient-radio-noise-and-radio-signals-received-via-/), report HF ambient noise comprising impulsive lightning plus a background component resembling AWGN. That supports testing burst clustering and a continuous background separately, not assuming every lightning event is a sparse isolated impulse.
* **Whistles and swept emitters are tracks, not stationary notches.** The operational New Zealand whistler detector study [Collier et al. (2009)](https://agupubs.onlinelibrary.wiley.com/doi/full/10.1029/2008RS003957) describes typical VLF whistlers sweeping downward from roughly 10 kHz toward 1 kHz in about a second, and reports that high man-made noise affected one antenna channel enough that the detector used the other. This is natural VLF evidence, not a model of HF interference or audio-band Matrix whistles. Its useful transfer is methodological: detect a bounded time-frequency trajectory with scale/parameter uncertainty and competing clutter, rather than treating a moving line as a sequence of persistent stationary tones. A separate historical [75-baud HF chirp modem experiment](https://digilib.itb.ac.id/gdl/view_data/a-chirp-modem-incorporating-interference-excision) reports adaptive rejection over a 170 km skywave link. It shows that structured rejection has worked in one deliberately chirp-based modem; its waveform, detector and channel do not establish benefit for keyed multi-tone Matrix FSK.
* **Power-related interference can be comb-like without being an ideal fixed comb.** The [ITU-R SM.2155 HF man-made-noise measurement report](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-SM.2155-2009-PDF-E.pdf) describes heterogeneous device emissions and measurement/site dependence. Fleming, Stott and Salter's [BBC HF power-line telecommunications field trial](https://downloads.bbc.co.uk/rd/pubs/whp/whp-pdf-files/WHP116.pdf) found substantial reception interference and substantial mitigation from transmitter-side spectrum notches in its tested outdoor setup; the authors also identify constraints that prevented a fully comparable assessment. A power-line-noise study in another band, [Gajda et al.](https://www.sciencedirect.com/science/article/abs/pii/S0926985103000417), found only 20–50% of measured noise energy in the regular mains-harmonic component, with amplitude/frequency variation over 5–10 s. It is not HF evidence, but is a useful counterexample to modeling all mains-associated noise as stable exact harmonics. Harmonic spacing, frequency drift, modulation, bursts and broadband residue should be varied independently. An apparent AM sideband pattern or dense comb is a hypothesis, not proof that every occupied Matrix tone is expendable.
* **Ignition pulses are measured HF interferers, but source labels do not supply a universal pulse model.** Egidi, Galliano and Nano's [1977 HF short-wave ignition study](https://trid.trb.org/View/79691) measured vehicles at relevant elevation angles for a fixed-service receiver scenario. A later [vehicle ignition-pulse study](https://www.hplpb.com.cn/en/article/doi/10.11884/HPLPB202032.190441) measured car and truck spectra and modeled propagation to a 10 m monopole; in that setup the truck emission was 14 dB above the car and raised the low-frequency noise floor by 1–2 dB at 30 m. These are scenario-specific radiated measurements, not baseband samples or a Matrix decoder trial. They justify pulse-train and front-end-blocker cases, including repetition/jitter and recovery tails, while keeping source distance, antenna and receiver linearity explicit.

## Design and test implications

1. Keep a matched untouched branch/control and make candidate handling morphology-specific: drifting-track evidence for swept energy; per-line or grouped evidence for combs; robust time-domain reliability for bursts; and a separate background/noise estimate. A detector may share prepared evidence across hypotheses, but its state, warm-up, expiry, and reset behavior must be causal and bounded.
2. Test mixtures, not only isolated exemplars: each family alone and in combinations, with interference-to-wanted power referenced before receiver filtering; sweep frequency/bin alignment, drift rate, line count/spacing, duty cycle, amplitude, pulse width/repetition, wanted-tone collision, and short/long wanted holds. Include low-SNR wanted FSK with the same noise/fade/clock/calendar in treated and control trials.
3. Measure probability of correct reception, missed valid words, wrong-word admission and false physical completion at controlled thresholds. Removed or downweighted observations are erasures/reduced reliability; they cannot count as quiet evidence. Include transition/gap/retune and clean/no-message controls. A cleaner spectrogram or lower residual power is not a reception result.
4. Separate recoverable post-capture contamination from analog overload, clipping or AGC recovery. Software injection after capture does not validate pre-ADC behavior. Include modeled front-end effects only as explicitly labeled cases, and report when a captured waveform has already lost information.

The combined evidence supports pursuing automatic rejection as a portfolio with uncertainty and damage accounting. It does not support a blanket comb/whistle/impulse classifier that always suppresses, a single pulse distribution, or a sensitivity guarantee. Existing local replay evidence includes both recoveries and regressions; any candidate needs fresh low-SNR, per-family and mixed-family matched trials plus complete-receiver cost measurements.

## Implementation cross-check

[Khan and Aguado, ION GNSS+ 2024](https://www.ion.org/publications/abstract.cfm?articleID=19819)
distinguish periodic interference from moving frequency-modulated interference.
The [multiple-notch study in *Applied Sciences* 11, 1331](https://doi.org/10.3390/app11031331)
also gives a useful comparison for the cost of removing multiple spectral lines.
The navigation waveforms differ from Matrix. These papers motivate separate
measurement intervals and testing for wanted-signal loss. They supply no
Matrix detection thresholds. The [Linrad blanker discussion](https://www.sm5bsz.com/linuxdsp/blanker/fp/fpblank.htm)
identifies keying clicks from blanking strong carriers. This motivated applying
a bounded limiter to residual energy after narrow rejection.

For a locally linear chirp with slope `a` Hz/s, motion during a transform of
duration `T` is `|a|T` Hz, or `|a|T²` bins. For 64 ms, one bin of motion
corresponds to about 244 Hz/s. For 8 ms it is about 15,625 Hz/s. This is
a theoretical scale for localization, independent of SNR. The shorter
transform alone has coarse bins. Phase advance between neighbouring
transforms refines the center, subject to coherent motion and wrapping.
This motivates a short estimator driving a continuous blocker rather than
subtracting an entire predicted frame. A 256 ms stationary view gives
3.90625 Hz bins for closely spaced lines at 8 kHz.

The [receiver trials](../../docs/validation.md#additional-interference-families)
found a non-additive failure. A 50-bit page survived a comb alone and
ignition alone, then failed with both. Removing detected excess from the
next detector inputs alone did not fix it. Correcting the internal filter
states as well recovered the page. The calculation uses the instantaneous
gain of a mixed double blocker. For per-section gain `g` and output mix
`m`, the derivative of its output with respect to the current sample is
`1 + m(g² − 1)`. With coefficients held for this sample, propagate the
estimated excess backwards through the cascade using that factor. Subtract
the corresponding input, first-section and second-section excesses from
the saved histories. This avoids fitting a tick as a lasting change to the
line. It does not reconstruct missing DATA or undo analog front-end damage.

The longer-aperture alternative (512 ms, same confirmation logic) lost
the interrupted AM trial. More frequency resolution alone did not resolve
the timing and near-coincidence trade-off. Revisit it for slower signals
with independent support for neighbouring sidebands. A permissive sweep
trigger also degraded a recorded New Mexico satellite background. Requiring
travel across the predicted error interval restored the earlier result.

## Joint rejection and integration time

The receiver can have several interference sources at once. [Giles,
*On the Design of HF Radio Modems*, chapter 8, equation 8.11](https://digital.library.adelaide.edu.au/server/api/core/bitstreams/384f25b6-afdc-47cc-8eaf-9987ffc66361/content#page=103)
studied a 16-tone HF receiver with both impulsive noise and swept
interference. The useful analogy is the joint estimation of local
disturbance power in time and frequency, with a positive lower bound.
A long average alone is slow to follow motion. A frequency comparison
inside one short interval can miss a broadband crash that raises most
bins together. See also the [7 MHz measurements of Witvliet et al.,
section 3.7](https://www.mdpi.com/2073-4433/14/3/529). Their objective
was estimation of background noise. Our desired signal must survive.

[Li et al., figures 6 and 7](https://arxiv.org/pdf/2308.05262#page=8)
compare the order and domain of robust processing for satellite navigation.
Their simulations give reasons to test distinct impulse and carrier
treatments and to measure the cost on clean data. The waveform and
acquisition statistic differ from Matrix FSK. None of these sources
supplies a Matrix decision threshold or a transferable sensitivity gain.

### What failed in the native receiver

* Tracking more lines alone still failed on the original strong mixture.
  With just the intermittent burst term removed and the three remaining
  components at their original levels, a configured-start first-word
  diagnostic recovered all 12 trials at +20, +30 and +40 dB nominal
  aggregate interference. This was a component ablation without quiet
  closure. Its labels describe the original mixture. The burst generator
  holds a random complex value in each pulse with a short rise, so abrupt
  edges can spread its energy across many frequency cells.
* Unconditional spectral suppression cost a weak clean success. A
  redescending weight that sent every large peak back to the background
  lost some **strong** clean words at 44 and 50 dB-Hz. Keeping bounded
  contrast for a tone carrying over a quarter of the normalized look
  energy preserved those trials. Broad impulses also need a separate
  time reference. Compare the present floor with earlier disjoint views
  and limit the influence of a single look on the physical-bin estimate.
* A 320-look HF case showed the converse. A line hidden in the fluctuations
  of a 16 ms look can dominate a 5.12 s sum. Short-term weighting alone
  delivered zero of five words under +10 dB mixed interference. Scaling
  the integrated powers by a delayed, disjoint per-position reference
  recovered all five. The trigger above the median scales approximately
  with inverse square root of the number of looks, as for averaged
  independent exponential powers. Actual bins and fades can be correlated.
  The multiplier and gain bounds are engineering choices.
* More aggressive sample limiting in the presence of a comb did not
  solve the strongest mixture. The retained limiter still spends at
  most one credit per six samples in the long run. Revisit clustered
  burst estimation if it improves the joint and clean controls without
  converting occupied slots into quiet. See the [paired results and
  remaining misses](../../docs/validation.md#joint-interference-rejection).
* To distinguish line association from lack of energy, hold both 11-tooth
  supplies stationary with the same aggregate power, noise and starting
  positions. Four +20/+30 dB DATA scores rose from 3.15–3.69 to
  14.30–15.27. In the first +20 dB word, of 674 long-transform candidate
  peaks, 9 failed the shape check, 532 started tracks or lacked a match,
  20 failed phase/bin consistency, 18 failed the movement test and 95
  matched. With stationary teeth 674 of 704 matched. These counts concern
  the dense detector over a known word, before testing full closure.
  Enlarging the short tracker from eight to 24 lines helped. Tracking
  present lobe centers with one frame of bounded prediction helped
  further. Raising the velocity update fraction from 0.25 to 0.60 made
  tracking worse. The retained design shares the original width limit
  between detectors and keeps the satellite excursion test independent.
* Short, strong, relatively clean transmissions also need protection.
  The bounded-contrast rule alone lost the two-look TO-108 replay and a
  diffuse EME case. Preserve a concentrated main lobe and its immediate
  neighbours for one or two looks. Extending that exception to four
  looks lost some strong whistle and mixed cases. The concentration
  thresholds are empirical. A check confined to the central 2 kHz still
  lost the strong CB-class, fixed-dial word at seed 1 with the auxiliary
  beacon active. Its 13 auxiliary callsign decodes alone would give
  a misleading impression of success. Checking the full spectrum for
  a dominant lobe recovered the word and closure, with all six fixed-dial
  tests passing across the three seeds with the beacon enabled and disabled.

## Leakage between competing sources

The +30 dB aggregate trials at 21 dB-Hz exposed a limitation of
rectangular per-look spectra. In a first-word probe, after the IQ guard,
the mean of the median-based estimates over disjoint looks was 5.7–6.3
times the injected thermal level for the two moving supplies, and
9.5–11.3 times for the voiced-plus-FSK mixture. These ratios include
real interfering power. They do not measure a floating-point error.
Fewer than one percent of the sampled cells were below 1/256 of the
running reference. Merely removing the concentrated-peak exception
still missed both supply cases.

[Harris (1978)](https://doi.org/10.1109/PROC.1978.10837) explains the
trade between sidelobes, main-lobe width and noise bandwidth. The
frequency-local alternative follows the constrained cosine family of
[Stankwitz, Dallaire and Fienup (1995)](https://doi.org/10.1109/7.366309).
For a rectangular projection `z`, let `s` be the sum of the two adjacent
independent coefficients. With twofold zero padding these are indices
`k−2` and `k+2`, including across DC. Minimizing squared residual power
over a real coefficient gives

    a = clamp(real(z * conj(s)) / |s|², 0, 1/2)
    p = |z − a s|² / (1 + 2 a²).

Use zero taper for zero neighbour energy. The divisor compensates the
noise power of a *fixed* taper on white noise. After selection the
powers are dependent and no longer exponentially distributed. The
median and first-quartile conversions are reference scales. They do not
supply an analytic false-alarm probability. A fixed Hann pilot lost
ground on both supply trials. Using the smallest subband floor also
cost recoveries on the sweeping and voiced mixtures.

The [2026 amplitude-only interferometry study](https://www.mdpi.com/1424-8220/26/1/204)
discusses phase distortion when applying nonlinear apodization directly
to complex data. Its imaging results do not predict radio sensitivity.
Here the new estimate sets a bounded real gain on the original
coefficient in the noncoherent energy path. It never replaces the
coherent history with a rephased transform. The receiver still measures
the resulting row mean and variance across the complete position set.

Three controls mattered in the native trials.

* A detector driven by one strong peak lost clean 33–55 dB-Hz words.
  Require repeated, separated peaks in a Hann view before adapting.
  Train the trigger on the original full transform. Never learn twice
  from an overlapping or pilot-subtracted observation.
* Returning all large powers to the mean recovered the synthetic
  composites but left only 14/28 receptions on the recorded HF
  backgrounds. Keeping a capped contribution above each bin's learned
  floor restored 27/28. The weakest 2.5 MHz case remained unresolved.
  The gain constants are engineering choices. The primary set served
  for tuning, so the additional seeds and recorded controls matter.
* In Sub9 a five-position diffuse sequence can hold the same apparent
  spectral maximum for several frames. A power-only confirmation lost
  one interrupted Moderate replay. On identical IQ, bypassing the
  filter restored DATA at 8.85613 against an 8.62828 cutoff, followed
  by scored quiet. Raising the line threshold restored this input but
  lost a +10 dB drifting-carrier case. Comparing phase advance with
  the interpolated frequency distinguished the two more effectively.

See the [matched receiver results](../../docs/validation.md#crowded-hf-spectra-and-sub9)
for the working ranges, misses and checks through physical completion.

## Interference inside a long held tone

The Canadian [FH/MFSK error-performance analysis](https://publications.gc.ca/collections/collection_2020/isde-ised/Co24/Co24-3-1-86-001-eng.pdf#page=20)
and the [survey of interference suppression by diversity combining](https://doi.org/10.1049/iet-com.2014.0882)
consider how to weight the observations contributing to a symbol. Those
receivers have frequency diversity between hops. The long HF receiver here
remains on one dial. A line can keep contaminating the same physical
frequency across a large part of a message. A useful comparison therefore
includes learning that frequency's own background. Neither the independence
of the branches nor an ideal AGC can be presumed. See also the
[nonideal AGC study](https://doi.org/10.1109/26.655408).

### Theoretical scales

For a base look of length T, the independent frequency interval is 1/T.
A residual x/T advances a complex output by 2πx per look. Within a group
of M looks, sum z[n] exp(−2πjkn/M) and square the magnitude. Evaluate
integer k from −M/2 through M/2. For outer frequencies, a half-bin-padded
projection of the same short look reduces rectangular-window loss.
The reference centres complete whole cycles in T. The two neighbouring
padded bins are local projections with phase restarted every look.
The ±1/2 point therefore alternates sign between looks.

For independent Gaussian noise in nonoverlapping groups the relative
RMS of summed powers would be sqrt(M/N) for N looks. At 320 looks,
M=8 and T=16 ms, the local spacing is 7.8125 Hz, with a nominal 40
independent groups. With stride four the actual sum has 79 overlapping
groups. At 2560 looks there are 320 disjoint groups accumulated into 80
rows. For 20–160 looks the four-look sum slides by one and retains N−3
groups. Never include a group starting before the candidate hold. Overlap,
per-look normalization, fading, a learned denominator and selecting a
maximum all invalidate an independent-Gaussian tail calculation. The
square-root factor only sets a contrast scale. The decoder uses measured
row moments and its existing decision criteria.

### What changed the experimental decision

* Earlier and faster line tracking alone found more apparent peaks but
  missed the original three +30 dB mixtures. More aggressive weights on
  the original frequency grid recovered a +20 dB case but left the
  stronger mixtures unresolved.
* Four-look groups with a delayed background recovered the three original
  320-look mixtures. They lost two subsequent mixtures and one of two
  changing-source tests. Changing the averaging time or pooling adjacent
  positive contrasts did not reliably restore the latter. Eight-look
  groups recovered all three losses. Shorter holds retain four-look
  groups to limit the cost and the phase-stability assumption.
* Treating the initial untrained centre-only rows as equally trustworthy
  could overwhelm later useful evidence. On the other hand, rescaling
  every high-variance row broke exact single-tone energy and the
  half-tone arrival regression. Preserve concentrated on-grid evidence,
  including windows straddling two clean holds. Retain the ordinary
  estimate when clipped fine contrasts have no variance.
* Even on a fixed dial the digitizer can lose information irretrievably.
  One +40 dB mixture remained undecodable. Neither this result nor the
  matched positive cases establish an RF overload limit.

See [native receiver trials](../../docs/validation.md#long-hf-interference-and-drifting-sub9-lines)
for the geometry, real recording controls and device scope.

## Blocked openings and real HF

The [field replay](measurements/cedar-park-hf-20261228/replay.md)
exposed two different ways of losing a real signal. In the first 40 m
window the +6 dB injection completed with IQ conditioning alone and
with spectral conditioning alone. Together the earlier stages lost it.
After IQ conditioning a dominant keyed lobe could greatly exceed the
typical background. Flattening all very strong bins to almost the same
weight then cost too much contrast. Bypassing the entire spectral guard
when one bin carried a quarter of the energy gave up the −24 dB
reception. Raising the crowded cap everywhere from 1.25 to 4 lost a
+30 dB simulated voice plus FSK case. Scaling it for each **tapered**
bin separately between 10% and 40% of full coherent power retained both
extremes. This selection is empirical. The [analysis of noncoherent
MFSK interference by Hamdi and Pap](https://doi.org/10.1109/TCOMM.2010.08.080391)
likewise distinguishes spectral placement and interference shape.
Its error probabilities do not describe the keyed historical search.

On the longer Maryland call the normal search found the correct word
among its weak proposals. A supplied timing and a narrower detector
changed two variables at once. A limited coherent centre check on
blind proposals isolated the gain without using the expected message
or a particular timing. See [recorded results](../../docs/validation.md#blind-reception-on-recorded-hf).

Long integrations have a separate problem. A blocked opening and a
change of interferers can each leave many plausible positions in a
hold. Giving each of those rows the same leverage as an isolated peak
cost complete pages. The difference between the top two orthogonal
FSK energies has precedent as an erasure criterion in [Kim and Kim,
ICC 2003](https://doi.org/10.1109/ICC.2003.1204484). Compare also
[the 2018 study of reliability measures without channel state
information](https://doi.org/10.1155/2018/7318043). Those coding and
channel assumptions differ. Here the statistic uses background-scaled
position maxima and applies one bounded soft weight to the entire row.
This preserves weak evidence, conditional moments, public hypotheses
and the physical quiet rule. The 1/4 floor and four-unit range are
engineering choices. There is no implied transfer of a coding gain.

In the [continuous two-source trials](../../docs/validation.md#continuous-interference-through-a-blocked-opening),
clipping individual coherent groups at eight times a median-derived
noise mean, changing the cap on individual contrast, and pooling
adjacent frequency samples each left both 320-look development pages
unrecovered in separate trials. Estimating preferred residual frequencies
across holds also recovered pages when combined with reliability
weighting, at the cost of additional state and vulnerability to persistent
lines. Restricting untrained row leverage and using the peak gap worked
without a residual-frequency prior. A more aggressive weighting trial
failed the slot/closure check. Retest timing and absence whenever changing
the weight, even if the highest word score improves.

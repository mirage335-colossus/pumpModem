# Partial-tone fading, noncoherent FSK, and message-wide protection

Research note, 26 December 2026. Source inspection is against repository revision
`5df7a7769134c72ddafe8c078f989a33f804abba`; no modem test or field experiment
was performed for this note. Equations marked **model** describe their stated
simplifications, not measured Matrix receiver performance. This note concerns
what the receiver does *inside* a tone and its interaction with message-wide
coding; it does not propose a final modem design.

## Why this layer matters

A ten-bit DATA word is represented by a sequence of tone placements; it is not
one indivisible tone. A fade can suppress whole placements, part of each of
many placements, or the particular placements that distinguish two candidate
words. A full-message permutation can distribute intact placements over the
message but does not create new information, reconstruct samples lost inside a
placement, or guarantee every competing codeword remains distinguishable.
Conversely, improving a per-tone detector does not protect an isolated word
whose entire set of placements falls in a long blackout. Both timescales must
be designed and validated together.

The physical link can also keep a carrier present but rotate phase, shift
frequency, introduce multipath, change noise or AGC, or obscure acquisition.
A treatment limited to a known 0/1 amplitude mask is a useful stress test, not
a complete channel model. A receiver can usefully exploit the unblocked pieces,
but the price depends on whether their timing, phase, frequency and reliability
are known, and on how the alternative tones correlate over those pieces.

## A deliberately simple calculation

Let an ideal rectangular complex tone of duration `T` and energy `E` be
observed in white Gaussian noise. Assume the carrier and the tone boundaries
are known, phase is constant, and a deterministic on/off fade leaves a fraction
`q` of the time unblocked at unchanged amplitude. The full-duration normalized
matched filter has output signal amplitude `q sqrt(E)` and unchanged output
noise variance. Thus its output signal-energy term is `q² E`, even though the
actual energy in the received surviving samples is `q E`. At `q = 1/2` these
are −6.02 dB and −3.01 dB respectively. This is a **model calculation for the
full-duration filter**, not a universal penalty for a real decoder.

If the receiver is given the exact surviving support and phase model, the
matched filter normalized to that support obtains signal-energy term `q E`;
selecting support generally changes the correlations among competing tone
waveforms. This oracle comparison isolates the cost of integrating noise from
absent times. It does not show that an unknown, weak fade can be identified
without error, or that surviving 3 dB of energy suffices to decode a message.
If the phase reverses or drifts within the support, the coherent amplitude can
cancel even when much energy arrives. If the mask creates transients, Doppler
or multipath, the rectangular flat-channel assumptions need replacing.

If `T` is divided into `K` equal disjoint looks, taking power in each look and
then summing yields a different detector. For perfect rectangular sublooks,
let `q_j` be each look's surviving fraction. Its true-tone signal contribution
is proportional to `sum(q_j²)/K`; ideal received energy is proportional to
`sum(q_j)/K`. With binary whole-look loss the two are equal in this limited
true-bin signal term. With loss spread as `q_j = 1/2` through every look it is
one quarter of full, although half of the energy arrived. Shorter looks can
limit this mismatch, but add more separately squared noise degrees of freedom:
noncoherent integration has a noise/combining cost. Overlapping look starts
can serve timing hypotheses; adding overlapping observations as independent
would double-count correlated noise. The surviving samples also need enough
frequency discrimination.

A decisive qualification: frequencies separated by an integer multiple of
`1/T` are orthogonal over the **whole** unweighted tone, but generally not on
a shorter subinterval. For two equal-amplitude ideal tones separated by
`Δf = 1/T`, a contiguous surviving half interval has normalized complex inner
product magnitude `|sinc(π/2)| = 2/π`, not zero. For `K` contiguous equal
sublooks, adjacent full-tone-spaced tones have normalized per-look magnitude
`|sin(π/K)/(π/K)|`, approaching one as `K` grows. Here `sinc(x) = sin(x)/x`.
Even the shape of equal-duration surviving support can change this correlation:
the support `[0,T/4] ∪ [T/2,3T/4]` also retains half of each tone's energy,
but gives zero cross-correlation for this ideal tone pair. Thus two half-energy
masks can leave different distinguishability before any code is considered.
Some physical Matrix tone spacings and its base-look lengths differ from this
illustration; their actual Gram matrices must be computed from the configured
waveforms, windows, offsets and channel. This example rules out assuming that
finer energy bins alone automatically preserve all tone distinctions. A joint
complex-observation likelihood can account for correlation, at a computational
and model-estimation cost; unweighted sums of isolated bin powers need not be
optimal.

## Critical correction to an energy-only conclusion

The earlier [Fable theory synthesis](../Fable-5.2/70-what-theory-supports.md#2-is-a-decibel-of-margin-a-decibel-of-lost-energy)
correctly observes that, in an ideal independent equal-noise-bin model, the
*marginal distribution of the true candidate's summed energy* depends on the
sum of its noncentralities. It also mentions that surviving labels must
distinguish rival words. The introductory and section 2 language is too broad
if read as a general equality of word-decision error for any patterns with
identical retained energy: that equality does not follow from the true score's
marginal. Competitor scores share observations where the candidate labels
agree, so their joint distribution and pairwise differences depend on *which*
locations survive. This is not restricted to the visually extreme case of very
few surviving tones.

A two-placement counterexample makes the issue exact. Let the true word name
`[A,A]` and a competing word `[A,B]`, with orthogonal A/B observations in each
placement and equal nominal energy. Consider two masks, each retaining exactly
one entire placement and hence half the true word's energy. If only the first
placement survives, the two hypotheses generate exactly the same distribution:
no receiver can distinguish them from these data. If only the second survives,
the hypotheses place energy in different bins and become distinguishable; at
high SNR the pairwise error can be made small. The first mask therefore has
pairwise error one half under equal priors, while the second does not, despite
the same true-score marginal and retained energy. Common first-placement noise
cancels when the two candidate scores are compared. Permuting placements moves
the vulnerable time positions; it does not eliminate the vulnerability.

For a real code the relevant object is the minimum, over all distinct message
pairs and permitted loss patterns, of the *received pairwise distinguishability*
(or an appropriate divergence under noise and unknown channel). It is not
merely the total remaining energy or the minimum count of placements per word.
Adjacent channel models, shared bins, normalization, acquisition thresholds,
and false acceptance alter the joint law further. The earlier
[Fable surviving-label calculation](../Fable-5.2/calc/README.md#5-how-many-labels-must-survive)
is valuable for identifying this distinction, but its random-mask percentiles
are not an arbitrary-mask guarantee. The present counterexample is an
independent logical correction, not a claim that the exact two-placement code is
implemented or that a specific field failure was caused by it.

## What the present native implementation actually does

This is a snapshot, not a measured performance claim. It should be read with the
separate current-implementation audit in this directory.

* The profile declares base looks of 128 or 256 samples at 8 kHz, i.e. 16 or
  32 ms, and several numbers of looks per tone, including 1, 2, 4, 10, 20,
  40, 80 and 160 ([profile](../../../include/datapump/matrix/modem.hpp#L278)).
  A long word and a long tone are different durations.
* The noncoherent route accumulates short-look spectral powers; an optional
  coherent-symbol route adds complex look coefficients before power
  ([receiver options](../../../include/datapump/matrix/receiver.hpp#L165),
  [accumulation](../../../src/matrix/coded_mfsk.hpp#L343)). Overlapping onset
  phases are separately maintained; an individual sum uses disjoint looks.
  The choice is bounded by a modeled phase, carrier and diffusion comparison
  ([planner](../../../src/matrix/link_plan.cpp#L1626)); it is not evidence of
  either option's universal superiority under interruption.
* Each look is normalized using its observed total sample energy, including on
  non-hopping captures ([transform](../../../src/matrix/coded_mfsk.hpp#L236)).
  Candidate scores sum mean-subtracted placement powers, apply a variance
  normalization and additional tail correction, then select a ten-bit word
  ([scoring](../../../src/matrix/coded_mfsk.hpp#L681)). These are not the
  unnormalized fixed-noise energy sums assumed in the elementary model above.
  Their statistics and possible bias must be tested in the actual production
  chain. At this scoring point per-look time detail has already been combined;
  any new within-tone masking or adaptive combining requires earlier retained
  information or a bounded replay.
* The planner approximates timing/delay loss by a squared coherent support or
  a sum-of-partial-look response ([planner calculation](../../../src/matrix/link_plan.cpp#L2281)).
  That formula is useful for its modeled geometry; it does not establish
  arbitrary masked-channel decoding or whole-message reliability.
* The current coded-MFSK word interleaver has a maximum configured depth of
  seven; depth depends on geometry and FHSS disables this particular route
  ([grouping](../../../include/datapump/matrix/modem.hpp#L303),
  [placement](../../../include/datapump/matrix/modem.hpp#L341)). It spreads
  whole tone placements among words in each group, not an arbitrary-length
  whole message; a group can still disappear within a sufficiently long fade.
  The mapping and receiver address/search contract need to be considered in
  any proposed global design.

Existing tests include specified periodic phases and a blackout expected to
fail ([satellite interruptions](../../../tests/test_satellite_interruptions.cpp#L38));
those fixtures provide useful regression evidence, not a sweep over arbitrary
loss masks, sublook structure, or entire channel populations. None was rerun
for this research note.

## Candidate receiver approaches

No approach below is asserted optimal. Comparisons must hold payload, waveform
budget, observation, false-acceptance target, timing uncertainty and complete
receiver resources fixed. An algorithm whose search cost causes backlog is not
a complete-service win.

| Option | How it could preserve useful observations | Main risks and open questions |
|---|---|---|
| Existing short-look power accumulation | Keeps observations across phase changes without requiring stable phase over the whole tone; naturally supports parallel spectral projection. | More noise degrees of freedom; per-look normalization, correlated bins, cadence and unknown alignment matter. A fade recurring inside each look remains partly squared. Fixed equal weights spend noise budget on empty looks. |
| Coherent or partially coherent groups | Combine complex short looks when phase trajectory and frequency are sufficiently well known; evaluate several bounded phase/drift models or group sizes. | Unknown phase, loss inside group and Doppler mismatch can cancel; groups change noise/threshold distributions and increase search hypotheses. A universal long coherent window is not justified. |
| Soft reliability or blockwise adaptive weights | Preserve per-look or small-block sufficient statistics, infer shared channel/noise state jointly across many tones, and use a calibrated likelihood or bounded reliability weights. | At low per-look SNR a lost signal can look like ordinary noise; deciding from the same noisy candidate may bias selection and produce false positives. Estimate state without circularly assuming the correct message, and calibrate for changing interference and multiplicity. |
| Multi-resolution / limited replay | Keep a fast base route, retain shared immutable samples or projections for a bounded window, and reprocess ambiguous intervals with a small set of shorter/longer windows or phase trajectories. | Replays add memory, end-to-end latency and worst-case work exactly when signal is difficult. Admission and backpressure must be explicit; blind search cannot depend only on initially successful candidates. |
| Joint coded demodulation | Retain symbol likelihood vectors or calibrated bit log-likelihoods rather than only hard word decisions, then pass evidence to message-wide coding; optionally iterate. | Changes code/receiver interface and potentially wire format. Bitwise marginalization can discard dependence between bit labels; full symbol likelihood is larger. Iterations, convergence and early termination affect worst-case service. |
| Known-support oracle for research | Give a test-only detector the injected mask and, separately, known timing/frequency; compare against blind implementations. | The oracle is an upper-reference for that constrained detector, not a deployable stage or a general capacity bound; computing it cannot qualify a field result. |

Weighted erasure is not automatically helpful. Removing a truly absent look
can remove noise, but an incorrect erasure discards real signal and selecting a
look as “good” because it favored a candidate can manufacture apparent
confidence. A known-support receiver may supply a benchmark for information
potential; report the gap to feasible blind or jointly inferred receivers.
Similarly, time diversity gives statistical benefit only to the extent that the
channel states are sufficiently different; distinct looks do not by themselves
prove independent fades.

## What published work supports

* [Bar-David and Butman, *Performance of Coded, Noncoherent, Hard-Decision
  MFSK Systems*](https://ipnpr.jpl.nasa.gov/progress_report/XIII/XIIIN.PDF)
  analyze coded noncoherent MFSK with hard decisions and a phase-constant
  detection interval. Their ideal Gaussian channel does not study arbitrary
  sub-symbol erasures. It supports distinguishing detection interval from
  longer codeword duration, not a guarantee for this modem.
* [Annamalai and Tellambura (2001), *An MGF-Derivative based Unified Analysis
  of Incoherent Diversity Reception of M-ary Orthogonal Signals over Fading
  Channels*](https://www.ece.ualberta.ca/~chintha/resources/papers/2001/957180.pdf)
  derive average error formulas for square-law combining over several fading
  laws, including correlated branches, and consider energy-sharing diversity
  order. Their model-specific average-error results do not cover all ordered
  loss patterns, arbitrary shared spectral-bin correlations, or unknown timing.
* [Valenti and Cheng (2005), *Iterative Demodulation and Decoding of Turbo-Coded
  M-ary Noncoherent Orthogonal Modulation*](https://community.wvu.edu/~mcvalenti/documents/ValentiChengJSAC2005.pdf),
  DOI 10.1109/JSAC.2005.853794, derive soft metrics with or without fading
  amplitude estimates and report simulated gains for their coded cases. Their
  comparisons assume the channel/statistical model and include fully interleaved
  Rayleigh fading; the reported gains are not measurements of this receiver,
  nor a worst-case blackout guarantee. They also discuss the tradeoff between
  demapper/decoder iterations and performance.
* [Cheng's dissertation (2007)](https://community.wvu.edu/~mcvalenti/documents/ChengDissertation.pdf)
  studies coded orthogonal modulation, continuous-phase FSK and estimation.
  Its receiver assumptions and simulation configurations must be retained
  when reusing any metric: unknown noise, fading amplitude and interference
  change the correct reliability model. A metric that works in one channel
  cannot be assumed calibrated in a different one.
* [Cheng and Valenti, *Union Bound Analysis of Bit Interleaved Coded Orthogonal
  Modulation with Differential Precoding*](https://community.wvu.edu/~mcvalenti/documents/ChengValentiISITfinal.pdf)
  compare coded constructions under explicit AWGN and fully interleaved
  Rayleigh assumptions. Their bounds and simulations support research into
  soft and iterative designs; they do not prove a deterministic recovery
  guarantee for arbitrary concentrated interruption.

The [earlier Fable noncoherent review](../Fable-5.2/reviews/review-noncoherent-mfsk-partial-loss-and-combining.md)
contains extensive source-reading-status notes and theoretical calculations.
Reuse its numerical figures only with the detector, noise and independence
conditions stated there, and with the joint-competitor correction above.

## Minimum discriminating validation for future work

Predeclare waveform profile, sample rate, exact tone/look boundaries,
transmit payloads, source revision, search uncertainty, signal/noise and
interference definitions, target message failure and false admission, resources,
seeds, budgets and stopping rule. First run deterministic and tiny exhaustive
checks, then a bounded stratified campaign and fresh holdouts. Report each
scenario separately, including failed or incomplete work. Include noise-only
and wrong-address trials, not just correct-payload successes.

1. **Mask placement:** for small codes enumerate all masks up to a stated
   budget and all candidate pairs; for realistic sizes stress contiguous loss
   at every group boundary, prefix/suffix, random masks, and masks targeted at
   pairwise distinguishing labels. An adversarial test is a guarantee only if
   coverage or a proof warrants it.
2. **Within-tone structure:** sweep one long fade across each look boundary;
   use periodic gates with phase, duty and period swept around tone, look and
   stripe periods, plus slow period drift and nonperiodic clusters. Match total
   received energy across cases to expose structure-dependent losses. Include
   partial attenuation, phase jumps, carrier drift, colored or impulsive noise,
   and change points, separately and in representative combinations.
3. **Oracle ladder:** evaluate known message timing/frequency plus actual mask,
   known timing/frequency only, then blind acquisition and reacquisition. Keep
   the same samples. This distinguishes intrinsic detection loss from channel
   state inference and from failing to find the signal; it does not imply that
   the oracle is achievable in service.
4. **Likelihood quality:** verify log-likelihood calibration, error versus
   erasure classification, correlated-tone effects and false admission. Test
   mismatch in noise and gain, carrier trajectories, very weak surviving tones,
   and correlated phases. Check all candidates, not just the true-score
   histogram, and examine pairwise confusion and message integrity.
5. **Complete service:** measure end-to-end payload delivery, re-acquisition
   after fades, latency, actual executed arithmetic, CPU/GPU work, peak memory,
   and backlog under one received stream. Do not equate a fast kernel with
   receiver throughput. Measure any retry, repeated search, retained-buffer
   and false-candidate costs, including hardest unsuccessful acquisition.

A successful finite campaign establishes performance only for its conditions.
An analytic guarantee requires a specified code, channel/observation model,
loss budget, synchronization assumptions and decoder, plus an actual proof;
no universal guarantee follows from a clean RF channel, an interleaver depth,
or this note's arithmetic. Better receiver and coding architectures may still
be found.

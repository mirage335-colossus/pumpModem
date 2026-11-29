# Variable-clock correction to Fast FSK energy bounds

This is a theoretical correction under investigation, not a waveform trial or
a completed receiver qualification. The existing finite-frequency moment proof
in the [FSK compatibility record](fast-fsk-compatibility.md) concerns stationary
held tones and diffuse spectra. A bounded clock rate can vary within a core;
one constant carrier-offset search does not make that map affine. The newer
real-input covariance image bound addresses bounded sample increments, but
does not by itself establish the correct/competing trace retention of that
warped signal.

The [timing-model](fast-fsk-timing-model-bound.md) and
[OFF-gap](fast-fsk-off-timing-bound.md) findings remain valid within their
recorded scopes. This correction neither deletes their reference calculations
nor assumes that a failed sufficient bound makes FSK physically impossible.

## Minimal centered mean-square bound

First condition on a deterministic clock trajectory, or require the clock to
be independent of the diffuse Gaussian signal. Let its physical-time map be
`phi(t) = t + u(t)` with `|u(t) − u(s)| ≤ c |t−s|`. A constant center shift can
be absorbed into a stationary envelope and carrier phase. Under the existing
proper uncorrelated-delay model, individual delay paths may absorb their own
constant center phases; that would need reconsideration for correlated delay
components. Uniform per-delay mean-square bounds combine by their uncorrelated
powers, not by an L1 sum over an arbitrary number of PDP components.

For a proper stationary held-tone envelope with normalized absolute spectral
second moment at most `F²`, spectral representation and
`|exp(i x)−1| ≤ |x|` give

```
E |x(t+d) − x(t)|² / E |x(t)|² ≤ (2 pi F d)².
```

Thus the normalized RMS error on a centered core is bounded by

```
beta_core ≤ 2 pi F c sqrt(mean(t_n²)),
mean(t_n²) = (N²−1)/(12 Fs²).
```

The real carrier projection has the same mean-square inequality under the
proper-process assumptions. No Gaussian Doppler PSD, sparse path, bounded
spectral support or constant clock slope is required. A convenient conservative
frequency bound is absolute carrier plus common-offset allowance plus RMS
Doppler/residual allowance. When transmitter carrier time and receiver channel
time are different maps, their separate frequency-rate products must be added
by the RMS triangle inequality, for example
`abs(f_carrier) c_relative + sigma_D c_RX`; applying one audio-frequency factor
to an RF-domain clock map would be incorrect.

The bounded comparison here concerns variable baseband clocks. At RF=30 MHz
it retains the existing unknown constant RF offset plus separately charged
Wiener phase reference; it does not newly claim that arbitrary RF oscillator
drift is covered. A ppm accuracy range alone does not specify that temporal
law. If a variable RF reference is required, its separate phase-rate factor
is set by RF frequency times RF clock error, and needs a distinct calculation.

This is conditional Gaussian analysis. A signal-dependent selected physical
clock path would require its own selection argument. Receiver selection among
candidate geometries also cannot narrow the actual physical clock contract.
Wiener phase noise remains a separately charged perturbation; it cannot be
inserted into a finite spectral second moment by naming it a clock rate.

## Complementary leakage gives a sharper correct trace

Let `P` be the wanted orthogonal projector. The unfiltered stationary reference
and its clock-warped version have normalized expected total energy one. If the
old ideal correct trace satisfies `E||P x||² ≥ R_ideal`, the complement obeys

```
E||(I−P) x_warp||² ≤ (sqrt(1−R_ideal) + beta_core)²,
R_warp ≥ max(0, 1−(sqrt(1−R_ideal)+beta_core)²).
```

Clip the latter lower bound to `[0,1]`. This is often sharper than applying the
direct projection inequality `(sqrt(R_ideal)−beta_core)²`. It is valid before
filter/rounding/phase coupling and cannot simply replace a lower bound for a
filtered input whose total trace is no longer one.

For the sum of competing projectors, an operator bound `K_comp` gives the
conservative upper bound

```
C_warp ≤ (sqrt(C_ideal) + sqrt(K_comp) beta_core)².
```

The existing bank-operator bound can be used; no independence between buckets
or tone choices is assumed.

## Finite-kernel lag correction

A safe preliminary bound propagates the whole warp error through downstream
kernel L1 gains, using a time domain expanded by every required FIR lag. This
can be very loose. A stronger bound is available when stage coordinates and
actual coefficient rows have been bound explicitly.

For a deterministic, possibly row-varying finite kernel `h_j(t)` with lag
`tau_j`, compare its output on `x(phi(t−tau_j))` with the ideal sample
`x(phi(t))`. Add and subtract the frozen local-time row
`sum h_j(t) x(phi(t)−tau_j)`. Its ordinary uniform response error is bounded
by the native row's `e0 + L sigma`. The clock commutator uses

```
phi(t−tau_j) − (phi(t)−tau_j) = u(t−tau_j) − u(t),
|...| ≤ c |tau_j|,
beta_lag ≤ 2 pi F c M1,
M1 = sup_rows sum |h_j(t)| |tau_j|.
```

This charges clock variation over the finite kernel without multiplying the
entire core's phase error by the L1 gain. The native resampler already reports
an absolute lag moment, distinct from its signed frequency derivative bound.
Its existing response certificate explicitly does not qualify changing clock
trajectories; the displayed commutator is the additional proof obligation.

Composition must respect actual order. A pre-propagation source/DAC kernel
acts on a held tone, while a post-propagation capture kernel sees the diffuse
held-tone process. Distinct clock maps, clock stretching, multistage coordinates,
phase-dependent coefficient rows and downstream gains must be charged at the
stage where they occur. A combined post-kernel moment is usable only after
those kernels have been put in a justified common time coordinate. In
particular, an affine source-converter error already present in the old
receipt is not automatically a nonaffine source-clock certificate.

The read-only native stage audit establishes the following narrower binding:

- Native Fast requests fixed nominal software conversion. Its physical DAC
  and ADC clock maps lie outside the software resampler.
- In the ordinary native path, the transmit FIR sees the unwarped digital held
  tone. Physical DAC reparametrization follows that FIR, so its uniform tone
  error survives reparametrization without a transmit commutator charge.
- The synthetic live path's native transmit FIR sees an already rendered
  affine Gaussian channel stream before the physical hardware clock map.
  The current synthetic source converter itself has a fixed affine map.
- The receive FIR acts on the physically warped input and needs the lag
  commutator. Its absolute moment is measured in nominal input hardware
  seconds, equal to local receiver logical seconds under fixed conversion.

The currently exposed composite moment is
`K_RX M1_TX + K_TX M1_RX`, with gains at least one. Its receipt includes the
existing `1/(.999²)` stretch. At the admitted clock bound `c ≤ .001`, that
factor dominates the needed endpoint coordinate conversion (at most
`1/(1−c)`), so this composite is a conservative available upper bound for the
receive-stage lag moment. It must be used in that audited role, rather than
as evidence that every physical map is one common affine warp. The fixed
affine source converter needs no new source moment charge for this scope;
allowing its software map to become nonaffine would reopen that obligation.

Write `D_clock` for a safe sum of the separate frequency-rate products, for
example `abs(f_audio) c_relative + (abs(f_RF_offset)+sigma_D) c_RX`. With the
existing aggregate clock bound covering both maps, a conservative common form
is `(max_audio_frequency + common_offset_bound + sigma_D) c_aggregate`.
The resulting scalar correction is

```
beta_core = 2 pi D_clock sqrt(mean(t_n²)),
beta_lag = 2 pi D_clock M1_receipt,
beta_filter = beta_filter_old + beta_lag.
```

The core warp is charged once before filtering; the receive commutator is
added to the Gaussian filter error. Multiplying the whole core error by the
post-filter gain is unnecessary under this stage binding. Every term still
requires outward numerical evaluation in the native implementation.

After a justified filter/lag RMS bound `beta_filter` is assembled, the wanted
trace can use `(max(0,sqrt(R_warp)−beta_filter))²`; the competitor bound pays
`sqrt(K_comp) beta_filter` as before. Nonlinear rounding and phase terms still
follow separately, including any dependence of their bounds on the changed
Gaussian amplitude. The latter uses `1 + beta_filter`; the warped ideal input
still has total trace one, so `beta_core` is not added to that amplitude again.

For an application path that scores unconverted ADC samples, the application
capture FIR is absent and its receive moment is zero. The transmitter's filter
error and physical support remain present. The actual ADC working rate, rather
than the configured wire rate, determines `t_n` and the core second moment.
That geometry must be identified explicitly before applying these formulas.

## Covariance cap must describe the same Gaussian reference

The direct variable-increment real-image calculation can bound the unfiltered
warped input's largest covariance eigenvalue, `lambda_warp`, independently of
the retention comparison. It does not need another `beta_core` charge if its
own assumptions cover the actual clock path. A consistent filtered cap is

```
lambda_filtered ≤ (sqrt(lambda_warp)+beta_filter)².
```

Here a normalized RMS perturbation bounds the perturbation covariance operator
by its trace, and covariance cross terms are handled by the L2 triangle
inequality. Using a stationary cap without warp coverage, or charging a new
retention model while keeping an incompatible covariance cap, would be
unsound. Adding `beta_core` a second time to an independently qualified direct
warp cap is unnecessary. Gaussianity remains conditional on the clock maps;
the separately charged random phase cannot be silently put into that reference.

## Severity at the recorded 20 ms candidate

The existing bounded native output
`local-evidence/fast-fsk-timing-base-overrides.txt` reports a four-tone,
62.5 Hz-spaced SSB profile at 10 Hz/3 ms with the crystal/IC-7100 declarations.
For a 20 ms timing base, both RF=0 and RF=30 MHz selected `J=1`, real rank six,
4634 samples at 48 kHz (`L` approximately 0.0965417 s) and capture floor
44,100 Hz. Before this variable-clock trace correction, its retained-energy
lower bounds were approximately .762143 and .761712 respectively, with
competing bounds .0984999 and .0985439.

That checkpoint used compatibility source SHA-256
`5e215789bf9b0abd91010be4187b396066e1e5eff06d6ee6e2ae4c1668689c8b`,
Fast archive
`774faf3c696dcac1d4eb7ff394146a4c160fb9a75adb28edc0a30f3faf8a9db6`
and calculator
`ad721d98c60268a4314d08f2e7f25a12958dae91bc4df8cc2109faac42bf4746`;
the original hash receipt is
`local-evidence/fast-fsk-timing-base-integration-hashes.txt`.
Those values remain the original calculation, not corrected-clock results.

Using approximately 100 ppm, audio spectral RMS near 1.6 kHz and that core
length in the centered bound gives a rough `beta_core` of .028–.029 before
finite-kernel lag costs. This is a hand-estimated scale, not an executed new
calculator result. The direct retained-root headroom above the .75 threshold
is only about .007. The gap is therefore material and cannot be ignored, even
though the complementary-leakage bound can be sharper. A first rank failing
the corrected sufficient bound does not reject the whole profile: a wider
supported bucket may recover enough ideal trace while still meeting the
unchanged competing-energy condition.

## Bounded next native calculation

After the stage audit and independent math review, use the same compiled
compatibility implementation to print corrected scalar receipts for the held
four-tone wider profile at RF=0 and RF=30 MHz. Start with the independently
selected 20 ms base and every existing bucket width `J=0...4`, allowing its
existing local-floor search. Report old ideal R/C, exact core second moment,
each stage's rate/frequency factor, K/M1/support, core/lag/filter RMS charges,
corrected Gaussian and final R/C, and direct/filtered covariance caps. Preserve
the exact `.75` and `3:1` admission gates.

If no width/floor at 20 ms passes, continue the already selected ordered
10 ms, 5 ms and T/256 fallback policy before concluding that this profile is
unsupported. Auto's noise screen must use the same corrected trace and
covariance reference; its earlier sufficient-SNR failure is not a channel
capacity theorem. No random draws, waveform generation, new modulation,
unbounded rank search or weaker clock declaration is needed for this check.

At this note's initial handoff, only the inequalities and existing checkpoint
were inspected. No production source was edited, no new numerical calculation
ran, and no corrected receiver/admission result is claimed. The stage-coordinate
audit has supplied the binding above. Independent final review found no combined
math blocker for the bounded native rank/floor check, conditional on these
stages and deterministic/independent clocks. The all-width native check remains
an explicit next prerequisite.

# Actual native marker weak direction and one-interval body guard

**Historical high-rate spread investigation; operating trials stopped.** The
[diffuse-FSK policy](fast-diffuse-fsk-policy.md) supersedes its operating premise.
The results below do not qualify QAM, phase, amplitude or OFDM for diffuse
spread, and they authorize no further waveform trial. They remain research.

Theoretical and historical native component calculation, 29 November 2026. This
extends the [marker observability analysis](fast-ssb-gaussian-observability.md)
and [marker calibration record](fast-marker-null-screen.md). Its purpose is to
test the remaining 0 dB weak-direction counterexample against the intervening
body checks. A failed payload decode cannot establish physical absence.

## Retained theoretical calculation

The retained source is
[`fast_weak_direction_body.cpp`](../../_appraisal/algorithms-fastModem/fast_weak_direction_body.cpp).
It is now a **pure theoretical matrix/window calculator**: no transmitter,
PCM generation, channel trial, receiver invocation, streaming frontend,
predictive estimate, low-power helper or quiet ledger. It uses the canonical
finite pulse and public symbol schedule as mathematical basis functions.
LAPACK SVD is an offline theoretical dependency only. Explicit historical
checks stop the calculation when the listed geometry fields or matrix
dimensions change. They do not detect every same-size public-symbol or pulse
coefficient change; changes to those canonical inputs require rechecking the
historical reference values.

This preserves significant theoretical content absent from the earlier
[`fast_quiet_joint_rank.cpp`](../../_appraisal/algorithms-fastModem/fast_quiet_joint_rank.cpp):
the exact ordinal-1 native window endpoints and 600-column nuisance construction,
the inverse-SVD coefficient reconstruction `h = V_A Σ_A^-1 v`, reconstruction
error and conditioning, and the fixed twelve-tap physical subspace inside the
full 25-tap nuisance bank. The retired waveform portion supplied the historical
observations recorded below; retaining an executable old modem experiment is
not necessary to preserve that research.

The current calculator normalizes `A h` to **unit raw known-component energy**
and prints all static/affine coefficients. It does not recreate a noise draw or
assign SNR. A historical coefficient norm normalized to measured noise energy
`E_n` is the corresponding unit-energy norm multiplied by `sqrt(E_n)`; the
original noisy-control values remain in the tables below. Matrix retention,
condition ratio, delay support and relative reconstruction error are independent
of that scalar normalization. At conversion time the calculator had not been
built or run: the delegated instruction explicitly prohibited builds and new
waveform runs. The subsequent pure-calculator reproduction is recorded below;
the historical waveform execution is not a test of the converted source.
The converted calculator's source SHA-256 is
`29b16211bb5c3f209f3375f66835af1b6a932ec49ac509e265fe9e2e4b3731c6`.

## Historical native boundary

Before this conversion, an appraisal translation unit included canonical
`ssb_local_fir.cpp` and captured raw matrices through an optional compile-time
callback. It reused the transmitter, frontend and receiver helpers for the
bounded controls. That source's identity and observations are retained below;
the callback and operating harness are no longer dependencies of this calculator.

The fixed profile is SSB v6, 48 kHz, 2,181.818181818 symbols/s, carrier 1,500 Hz,
the actual 256-symbol public marker at ordinal 1, sixteen-symbol fine pilots
after each sixteen data symbols, and a centered 25-tap half-symbol receiver
bank. The private diagnostic acquisition lock has exact epoch/clock, one
unit-gain atom at delay zero, and `public_holdout_nmse=.001`; the latter affects
body ridge regularization, not the marker subspace. A 2.7 ms local delay
declaration gives first delay −132 ticks and half-symbol spacing 11 ticks.

The exact exported matrices have 1,408 rows, 600 raw nuisance columns and 50
raw known-channel columns (25 static gains followed by 25 affine coefficients).
The production pivoted QR retains 348 nuisance directions. LAPACK SVD at
`1e-10` relative singular-value cutoff retains 330 on **the same exported
matrix**. These algorithms' cutoffs have different meanings; this discrepancy
is not a comparison using different source-column sets. The receiver decisions
below use its production QR, not the offline SVD projection.

For `A = U_A Σ_A V_A*`, the probe obtains the weakest right direction `v` of
`(I-P_U) U_A` and reconstructs physical channel coefficients
`h = V_A Σ_A^-1 v`. It checks `A h` against `U_A v` before normalization.
The offline nuisance projection still permits each unknown symbol contribution
to vary independently across paths. That conservative relaxation does not
enforce the common source-symbol structure of a physical convolution.

## Fixed controls and normalization

Only two geometries are checked; there is no support-window search:

| Control | Nonzero physical channel coefficients | Delay support | Applicable delay caveat |
| --- | --- | --- | --- |
| `union25` | All 25 static and affine pairs | −132 through +132 ticks, 5.5 ms | A union of compatible origins; one arbitrary combination exceeds the declared 2.7 ms spread. |
| `restricted12` | Fixed indices 6 through 17 in that same 25-tap bank | −66 through +55 ticks, 2.520833 ms | Within the 2.7 ms differential-delay declaration. The receiver and nuisance bank remain full width. |

Seed 421 supplies stationary white real PCM noise through the actual frontend.
The noise draw is taken at the actual ordinal-1 marker position; it differs
from taking the first output segment in the earlier standalone calculator.
For each control, `h` is scaled so that the raw **known public component**
`A h` has the same energy as that filtered noise segment: 0 dB raw known-marker
component SNR. This is not the full received marker's SNR. Unknown neighboring
payload contributions share the same physical channel, can be substantial,
and must not be omitted from the received waveform.

Three intervals of native analytic QPSK TX use deterministic payload bits
from seed `0x7a56117`. These random physical bits are not integrity-valid
source/FEC cycles and provide no codec result. Each integer-delay path applies
`(h_static + h_affine*(t-reference-center)/scale)` and the compensating
`exp(+i*carrier_omega*delay)` to the delayed analytic output before taking its
real part. This realizes the intended baseband delay coefficients; the affine
law is applied before the frontend so its receive-filter moment is included.
Precursors use retained future TX samples in this offline channel.
The negative relative delays can be made causal by shifting every path and the
public epoch by a common delay (with the corresponding affine time-origin and
carrier-phase changes); this run uses the explicit relative-delay coordinates.

The first diagnostic runs were linear but exceeded audio full scale. The final
replay scales the complete signal, noise and synthetic acquisition gain by the
same factor, making the maximum PCM magnitude 0.5. This preserves the intended
SNR and ridge/input ratio; the actual native decisions are replayed because
absolute numerical guards need not be scale invariant. The affine coefficients
can vary rapidly and are not evidence of a stationary 1 Hz Gaussian-fading
realization. These are general channel-model counterexamples, not natural HF
probability trials.

## Historical observed body evidence

The unscaled diagnostic established the following exact matrix and component
values. Its outputs are retained only until the final bounded replay is
reconciled; their purpose is to preserve the normalization correction.

| Quantity | `union25` | `restricted12` |
| --- | ---: | ---: |
| Offline minimum retained energy | 0.0445087517 | 0.0648246585 |
| Raw `A` smallest/largest singular value | 1.88912e−9 | 4.40046e−5 |
| Relative `A h` reconstruction error | 1.50152e−8 | 1.35802e−12 |
| Static-gain coefficient norm at unit input-noise variance | 9,524,925.8 | 526.8448 |
| Affine coefficient norm | 27,299,394.9 | 5,406.8193 |
| Gain-slope norm per input tick | 4,847.1937 | 0.960018 |
| Actual full marker signal/noise | 53.4148 dB | 0.29463 dB |
| Actual body signal/noise | 74.3788 dB | 22.0339 dB |
| Native marker `Z` | 0.111037 | −0.025580 |

Both marker scores fall below the candidate 0.15 cutoff. In the first runs,
each marker could calibrate the low-power helper, but all eight following
body units exceeded its frozen mean-power ceiling. Every body receipt stayed
`no_detection` without a calibrated power ceiling. No such receipt can supply
physical quiet. The enormous full-bank coefficients show why a nearly singular
raw channel direction cannot be interpreted as a weak whole-waveform channel.
The support-restricted case independently demonstrates the body guard with a
physical delay span inside the declaration.

In those first diagnostics, the native predictive prefix estimate was
available but not present, so it was not committed; the ordinal-1 predictive
estimate was consequently unavailable. No oracle channel state was inserted
to make prediction work.

The final rescaled replay passed both controls with PCM peak 0.5. The same
body decisions reached the actual production `SsbQuietRun`: **zero body power
credits, eight body vetoes, zero final quiet ticks, and no completion**.

| Final quantity | `union25` | `restricted12` |
| --- | ---: | ---: |
| Common signal/noise/lock scale | 1.37906663e−5 | 0.00701346145 |
| Physical static-gain norm after scaling | 131.3551 | 3.695006 |
| Native marker `Z` | 0.111037163 | −0.025579969 |
| Frozen marker mean-power ceiling | 1.93333395e−5 | 4.67358621e−5 |
| Minimum body-unit mean power | 6.27738426e−5 | 7.39409714e−5 |
| Maximum body-unit mean power | 0.002529721 | 0.003302931 |
| Predictive prefix present / committed | No / No | Yes / Yes |
| Ordinal-1 predictive body available / present | No / No | Yes / Yes |

The full marker/body SNR ratios changed by less than `1e-7` dB, and all quiet
guard decisions remained the same. Predictive behavior was **not** invariant:
the rescaled restricted control obtained a present prefix and a present body
estimate, with body coherence 0.227417, amplitude 0.181887 and projected power
`2.41428991e-5`. Rescaling noise and acquisition gain preserves their specified
ratio but does not prove that every regularization term and numerical guard
is homogeneous. The final physically bounded run is the acceptance control;
the initial oversized run remains a diagnostic with this recorded difference.

This measures body public-word, predictive and low-power evidence with exact
diagnostic timing. It does not qualify unknown-epoch acquisition, protected
payload recovery, Gaussian HF availability, or a sensitivity distribution. It
is one interval, not a six-second continuation trial or a bound on all possible
channels. The marker-only 0 dB limitation remains recorded; these controls show
why it does not automatically imply complete receiver premature completion.

## Historical provenance

Both final commands exited zero on the Ryzen 5 PRO 5650U host with Debian
GCC 14.2 and LAPACK/BLAS 3.12.1. The working tree is based on
`5b18e000a359911e5a40a777cd8ffccdb35be145`; this is a dirty-source experiment,
not release certification. The principal included source and archive hashes
were unchanged before compilation and after both runs.

| Artifact | SHA-256 |
| --- | --- |
| Probe source | `eb8d7cef9b9b3943755dab97fce20379eba6efd75c472acd70a7ec5a993c4aee` |
| Included canonical `src/fast/ssb_local_fir.cpp` | `007d6ae38d565e48c8850678e8596661a6b8eae2727117a833a56159e56e1a25` |
| Linked `libdatapump_fast.a` | `a4b6c3e28363258a7525ddde04b5e9d05a72d879d5ff5eba60980604e67be045` |
| Linked `libdatapump.a` | `28aa7488d711f1d3b0f9a8c23829afd0eccba2f1ae5c21169d466fbc3dc171b1` |
| Linked `libdatapump_fft.a` | `8ec251d8d0a0fa65c56a0f4fe94e6aef0dd841a8f19acad11cdfbb433a27b22e` |
| Executed binary | `54abaf5001fa926ba987a29bfd2d9b464587072cc1290f5d4e1170c19a11a24d` |
| Final `union25` output | `871847b0ac8643cbf812f1c2897d938f838744c478d4d0c25b5aab0458d10ced` |
| Final `restricted12` output | `a8ec89c861fe230696b628cf9b4a84ca3ad35d9ed433dd4ece512154ef179276` |
| LAPACK shared library | `7efae004d2cafae3d37c7690bbf3c1ad9e4cd01db01c125755d2db74f7a565b1` |
| BLAS shared library | `2b3fdbf8e9daa85ce62e449b9738cad4c8b50ba220342f51501c9ade19670895` |

The following command records the **retired harness at the source hash above**.
It is historical provenance, not a current waveform-test instruction; compiling
the converted source at the same path produces the pure theoretical calculator.

```text
g++ -std=c++20 -O3 -DNDEBUG -ffp-contract=off -fno-fast-math \
  -Wno-subobject-linkage -Iinclude -Isrc \
  _appraisal/algorithms-fastModem/fast_weak_direction_body.cpp \
  build/dev/libdatapump_fast.a build/dev/libdatapump.a \
  build/dev/libdatapump_fft.a build/dev/libdatapump.a \
  build/dev/third_party/xz/liblzma.a -lcrypto -ldl -pthread \
  /usr/lib/x86_64-linux-gnu/lapack/liblapack.so.3.12.1 \
  /usr/lib/x86_64-linux-gnu/blas/libblas.so.3.12.1 \
  -o /tmp/fast-weak-direction-body
/tmp/fast-weak-direction-body
/tmp/fast-weak-direction-body --restricted12
```

Independent read-only review verified the source/native archive/executable and
both final output hashes, the coefficient reconstruction and carrier phase,
normalization and scope disclosures, and the actual eight-veto/zero-credit
ledger result. No additional build or campaign was part of that review.

### Pure-calculator reproduction — 29 November 2026

The converted theoretical calculator was subsequently compiled and run in both
modes with a 30-second command bound. Both reconstructed the requested direction
and reproduced the historical minimum retained fractions: `0.04450875170412015`
for the full 25-tap union and `0.0648246584803442` for the restricted 12-tap
support. The respective reconstruction relative errors were
`1.501522296592244e-08` and `1.358018521238176e-12`. Both calculations normalize
the raw known component to unit energy; they contain no noise realization,
waveform trial or receiver qualification. The full union spans 5.5 ms and the
restricted support spans 2.520833333333333 ms; the historical declaration was
2.7 ms. Reproducing the matrix result does not admit either high-rate waveform
under the later diffuse-channel operating rule.

This build used the command above with output `/tmp/fast-weak-direction-theory`.
The source was `29b16211bb5c3f209f3375f66835af1b6a932ec49ac509e265fe9e2e4b3731c6`,
the linked Fast archive was
`8148401e11597648e9c9c4b33c5676448b7a15ecf663928f62f4cee8a815cdbd`,
and the executable was
`78ff796c513dddb56aee817fb959a08fafe0a72b2b0511cc43815ed8c1f2e204`.
The complete theoretical outputs have SHA-256
`84ea0f48f7524ad26124f4ad14160e50b24a3f04e01f789cda5894eeefac540d`
and `b36b14d984dbc38bd714b1be294b30fb28f3b981c24daa32fa06b5dec50e1728`.
They are retained with the calculator as
[`union25`](../../_appraisal/algorithms-fastModem/fast_weak_direction_union25.txt)
and [`restricted12`](../../_appraisal/algorithms-fastModem/fast_weak_direction_restricted12.txt).
These reproducible numerical values extend the earlier source-only conversion
review; the original experimental results and their narrower scope remain above.

The two final raw outputs in `local-evidence/fast-weak-direction-*-final.txt`
and the temporary binary are generated receipts of the retired experiment.
Their review purpose is complete; the coordinator may remove them under the
material lifecycle while retaining this research record and its hashes. The
matrix/window theory source and all historical findings remain. Current
diffuse-channel decisions must follow the new admission/FSK contract and cannot
reuse these body trials as operating qualification.

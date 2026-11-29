# Native recurring-marker absence-statistic screen

This is a **component experiment**, performed 2026-11-29, against the actual
`SsbLocalFir::marker_null_evidence()` and `SsbFrontend`. It supplies private exact
epoch and clock, and the calibration/holdout portions do not perform acquisition, model
selection, payload recovery or physical completion. Their continuing controls
are evidence that the statistic sees a signal, not communication-success trials.
The later -9 dB challenge additionally tests protected-body recovery with private
component inputs; it still does not test physical completion. There is no CFAR,
false-completion probability, real-time capacity or full-receiver qualification.

The purpose is to test the proposed low-statistic absence certificate before
freezing its cutoff. The provisional cutoff **0.55 is rejected**: continuing
acoustic signals at -6 dB reference SNR in AR(1) noise score below it. This agrees
with, and does not replace, the independent weakest-direction theoretical
counterexample recorded in the SSB observability investigation. That early
repeated-64-symbol theoretical proxy does not directly qualify the actual v6
256-symbol word; a later bound must use the real geometry. A theoretical
weakness remains material even if ordinary controls have a wider margin.

## Inputs and separation

The historical waveform driver was `fast_marker_null_screen.cpp`. It was
retired when the diffuse-channel admission rule prohibited its high-rate
spread trials. The methods, results, failures and source hashes below remain
research evidence; the historical commands do not authorize a replay under
the revised policy.
All measurements here use recurring **ordinal 1**: its preceding payload is
unknown, unlike ordinal 0's known preamble. Each input gets a fresh native model
because the API caches evidence by ordinal. The native finite TX/RX filters and
all received support are retained. No clipped or reconstructed frontend noise
substitutes for `SsbFrontend` output.

Two banks were declared before results:

| Bank | Native frontend | Marker | Lock supplied to model | Declared excess delay | FIR |
| --- | --- | --- | --- | --- | --- |
| SSB | 48 kHz, carrier 1500 Hz, cutoff 1200 Hz, decimation 4 | 256 every interval, profile v6 | exact epoch/clock, one path at delay 0/gain 1 | 2.7 ms | 25 taps, first delay -132 input ticks |
| Acoustic short | 48 kHz, carrier 1800 Hz, cutoff 880 Hz, decimation 8 | 192 every interval, profile v5 | exact epoch/clock, paths at 0/gain 1 and 240 ticks/gain 0.3 | 0 | 11 taps, first delay 0 |

The acoustic waveform is explicit single carrier, 1000 baud, QPSK, LDPC 1944
rate 2/3, depth 1, rolloff 0.20, pilots after 32 payload symbols, 16 training
blocks and amplitude `0.4*sqrt(2)/4.5`. SSB uses canonical capacity defaults.
The favorable lock is a diagnostic oracle. In particular the SSB Gaussian
channel's actual gain/phase is **not** passed to the model; its declared delay
forces all 25 taps despite the one supplied acquisition path.

**All banks and the later body challenge also supply synthetic acquisition
atoms and a fixed `lock.diagnostics.public_holdout_nmse=0.001`.** These are
private diagnostic priors, not estimates produced by actual acquisition. In
`SsbLocalFir` this near-noiseless prior controls body regularization through
`ridge = signal_power * max(0.001, centers_per_symbol * public_holdout_nmse)`.
The marker statistic T and its rank/retained-energy calculation do not use this
ridge, so the finite marker-score separation remains valid within the declared
synthetic channel-bank geometry. Body recoverability is conditional on this
extra regularization prior as well as oracle timing/clock/atoms; its failure
cannot establish the sensitivity of a fully acquired production model. The
separate canonical continuation test uses actual acquired state and no such
synthetic lock.

Continuing waveforms use the native fixed codec and `Transmitter`, with a
repeatable uncompressed 256-byte source, deterministic public salt, and the
first two complete physical intervals. Both clean and impaired controls use
identical source/salt. The SSB impaired control is the actual `SimulationChannel`
live-playback path: equal-mean-power two-path Gaussian fading, 1 Hz full Doppler
width and 2 ms delay, no oscillator/clock impairment or synthetic channel noise.
The acoustic impaired control is a causal echo of amplitude 0.3 at 240 input
ticks (5 ms). Signal prefixes include the complete recurring marker and finite
filter support; they are not six-second physical-quiet tests.

Calibration seeds are **421 and 423**, white noise and stationary AR(1) noise
with coefficient 0.7. Seeds **424 and 427** are reserved holdouts and were not
inspected during calibration. CLI holdout mode requires an explicit previously
frozen cutoff. The finite screen has 32 calibration trials: 8 noise-only, 8
continuing SSB at 20 dB reference SNR, and 16 continuing acoustic at -3/-6 dB
reference SNR. It deliberately does not estimate rare-event probabilities.

Reference bands are 300..2700 Hz (SSB) and 500..18000 Hz (acoustic). For unit
variance AR(1) with coefficient rho, the positive-frequency noise PSD factor is

`P(f) = (1-rho^2)/(1+rho^2-2*rho*cos(2*pi*f/Fs))`.

Its exact integral over `[low,high]` is

`I = Fs/pi * [atan(K*tan(pi*high/Fs)) - atan(K*tan(pi*low/Fs))]`,
`K = (1+rho)/(1-rho)`.

The added raw variance is `amplitude^2*Fs/(4*I*10^(reference_snr_db/10))`.
The named **nominal** reference-band SNR uses signal power `amplitude^2/2`.
Its noise scaling stays fixed across white and colored noise; using equal raw
variance would incorrectly label the colored controls. Echo and Gaussian fading
change actual received signal power and instantaneous SNR; this normalization
does not assert that their measured received SNR equals the nominal label. The
integrals are SSB 2400/10397.4072091 Hz and acoustic 17500/20082.6626946 Hz for
white/AR(1). Noise-only inputs have raw variance 1; the statistic is invariant
to their overall scale. AR(1) initialization is stationary, independent of TX.

## Calibration scores

`T` is the fraction of nuisance-projected observation energy fitted by the
nuisance-projected known-marker channel subspace. Lower values support absence.
All these native observations reported observable. No cutoff was applied in
calibration.

| Bank/control | Nominal reference SNR | Noise | T, seed 421 | T, seed 423 |
| --- | ---: | --- | ---: | ---: |
| SSB noise only | — | white | 0.242327423211 | 0.375762383184 |
| SSB noise only | — | AR(1) | 0.234626126608 | 0.382768649379 |
| SSB clean | 20 | white | 0.992667609449 | 0.993498970137 |
| SSB Gaussian 1 Hz/2 ms | 20 | white | 0.970267320400 | 0.986749204025 |
| SSB clean | 20 | AR(1) | 0.992688406965 | 0.993602770699 |
| SSB Gaussian 1 Hz/2 ms | 20 | AR(1) | 0.970178680051 | 0.986915749986 |
| Acoustic noise only | — | white | 0.078580583504 | 0.114862174228 |
| Acoustic noise only | — | AR(1) | 0.080902065239 | 0.113103452621 |
| Acoustic clean | -3 | white | 0.856827513426 | 0.856918480271 |
| Acoustic echo 0.3 / 5 ms | -3 | white | 0.869113497132 | 0.871765179866 |
| Acoustic clean | -3 | AR(1) | 0.641317120422 | 0.644110469535 |
| Acoustic echo 0.3 / 5 ms | -3 | AR(1) | 0.662658711487 | 0.675857039340 |
| Acoustic clean | -6 | white | 0.754695162632 | 0.750679777720 |
| Acoustic echo 0.3 / 5 ms | -6 | white | 0.773320585242 | 0.775061025965 |
| Acoustic clean | -6 | AR(1) | 0.487398411941 | 0.488322599648 |
| Acoustic echo 0.3 / 5 ms | -6 | AR(1) | 0.509458336907 | 0.525950100015 |

The observed SSB noise maximum is 0.382769. Acoustic continuing -6 dB AR(1)
controls reach 0.487398 clean and 0.509458 with echo. These directly falsify
0.55 as a safe universal absence cutoff. A smaller candidate might separate
these finite controls, but that alone would not establish reliability; the
independent theoretical weakest-direction control and fresh holdouts must also
be respected. After calibration was complete, the coordinator froze **0.40** as the next
bounded experimental candidate, before either holdout seed was run. This is an
experimental discriminator, not a universal qualification.

## Work, memory and provenance

| Bank | Marker rows | Nuisance rank | Channel rank | Minimum retained fraction | Raw support samples | Evidence workspace | Model workspace |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| SSB | 1408 | 348 | 50 | 0.0444650291781 | 6144 | 27,664,128 B | 1,675,072 B |
| Acoustic | 1152 | 215 | 22 | 0.220519221303 | 9728 | 11,274,912 B | 837,024 B |

The API does not expose the independent raw conditioning ratio/kappa; this
screen does not invent one. Rank, retained energy and actual measured input
norms are reported separately. Every trial prints raw/filtered norm, all work
geometry, frontend/model/evidence time, each workspace component and retained
capture capacity. The API's evidence workspace is the native temporary bound;
it is not a complete receiver workspace or throughput result. Native frontend
workspace is 24,840 B in each bank; raw/filtered capture capacity is 1,649,580 B
SSB and 2,121,540 B acoustic.

This CPU component execution used AMD Ryzen 5 PRO 5650 U (6 cores/12 logical
threads), GNU C++ 14.2.0, `-O3 -DNDEBUG -std=c++20 -ffp-contract=off`. No GPU was
used. Observed evidence times were approximately 1.34..3.48 s SSB; concurrent
integration work was allowed, so these are diagnostic costs rather than a
capacity measurement. Full native channel, codec and frontend work remains in
C++; Python only summarizes text rows.

Source is a shared dirty development tree, not a release/certification claim.
The linked native archive SHA-256 is
`96f04cd544bab377699afb4eaa63bae1a6bc3c419ebada77a84901a5981575c9`.
Reproducer source SHA-256 after adding disjoint continuing-only subsets is
`effed33e60415f5067e7dbbd07b7c5dc375c024b33c34b25a9846b36b973aa4f`;
its executable is
`b25f169508d019a673a0b3d399bedff973cb35a5ed4762d733ab3ae471632c0b`.
The earlier SSB noise-only pilot used the same computation before adding that
CLI subset flag, executable
`55deb84735cadf32fb532e5a252514213774c382c7252526801eba99ef6e4a7c`.

Compile using the same in-tree native static libraries as the application:

```sh
c++ -O3 -DNDEBUG -std=c++20 -ffp-contract=off -Iinclude -Isrc \
  _appraisal/algorithms-matrixModem/fast_marker_null_screen.cpp \
  -o /tmp/fast_marker_null_screen build/dev/libdatapump_fast.a \
  build/dev/libdatapump.a build/dev/libdatapump_fft.a build/dev/libdatapump.a \
  build/dev/third_party/xz/liblzma.a build/dev/libdatapump_background_noise.a \
  -lcrypto -ldl
/tmp/fast_marker_null_screen --phase calibration --bank ssb --noise-only
/tmp/fast_marker_null_screen --phase calibration --bank ssb --continuing-only
/tmp/fast_marker_null_screen --phase calibration --bank acoustic
```

The raw continuing SSB and full acoustic text rows are temporary current
validation evidence in `local-evidence/fast-marker-null-*-calibration.txt`.
Keep them while the marker criterion/physical-quiet investigation is unresolved;
once the relevant final measurements and limits are preserved here, remove
redundant run outputs and `/tmp` binaries. Research findings and the separate
theoretical calculations remain retained. The obsolete waveform driver has
been retired after preserving these findings.

## Frozen 0.40 holdouts

Seeds 424/427 were first inspected only after 0.40 was frozen. All 32
predeclared cases ran without changing waveform, timing, statistic, seed sets or
cutoff: 8/8 noise observations classified absent, and 24/24 continuing
observations did not classify absent. These are finite component results; they
do not establish a probability or qualify an operating receiver. The smallest
continuing score is 0.443664 (acoustic -6 dB, AR(1)), much closer to 0.40 than
the ordinary SSB controls. Additional sensitivity questions remain meaningful.

| Bank/control | Nominal reference SNR | Noise | T, seed 424 | T, seed 427 |
| --- | ---: | --- | ---: | ---: |
| SSB noise only | — | white | 0.285886212818 | 0.368421809383 |
| SSB noise only | — | AR(1) | 0.292077087588 | 0.375696187315 |
| SSB clean | 20 | white | 0.993339330865 | 0.994351983532 |
| SSB Gaussian 1 Hz / 2 ms | 20 | white | 0.994152904771 | 0.997885819034 |
| SSB clean | 20 | AR(1) | 0.993517332970 | 0.994203967073 |
| SSB Gaussian 1 Hz / 2 ms | 20 | AR(1) | 0.994259012715 | 0.997844633967 |
| Acoustic noise only | — | white | 0.100960374908 | 0.082993285681 |
| Acoustic noise only | — | AR(1) | 0.102926693187 | 0.080757036817 |
| Acoustic clean | -3 | white | 0.838422049314 | 0.862396467613 |
| Acoustic echo 0.3 / 5 ms | -3 | white | 0.852322644089 | 0.873618988962 |
| Acoustic clean | -3 | AR(1) | 0.606426487951 | 0.643991893371 |
| Acoustic echo 0.3 / 5 ms | -3 | AR(1) | 0.630685362259 | 0.663418865404 |
| Acoustic clean | -6 | white | 0.720412544546 | 0.763025374627 |
| Acoustic echo 0.3 / 5 ms | -6 | white | 0.741333105671 | 0.779792168441 |
| Acoustic clean | -6 | AR(1) | 0.443663984233 | 0.489289419094 |
| Acoustic echo 0.3 / 5 ms | -6 | AR(1) | 0.468084559754 | 0.508568755441 |

Command: `/tmp/fast_marker_null_screen --phase holdout --cutoff .40`.
The archive/executable/source identities are unchanged from the complete
calibration execution above. No retuning from holdout outcomes was performed.
Raw holdout rows remain temporary current evidence in
`local-evidence/fast-marker-null-holdout-040.txt` under the same cleanup trigger.

## Frozen-cutoff sensitivity challenge at -9 dB

After the untouched holdouts, the coordinator requested a single cheap challenge
to the original signal margin: select the **actual clean -6 dB acoustic preset**
and lower its input SNR by 3 dB. Seed **431**, a fixed uncompressed 256-byte
public source, and cutoff **0.40** were declared before execution. White noise
is a baseline and AR(1) coefficient 0.7 is the sensitivity challenge. No new
seeds or cutoff tuning followed the result.

Unlike the earlier 1000-baud bank, this waveform is 920.146126747 baud. Its
actual native frontend is cutoff 832.087676048 Hz/decimation 9; all other waveform
parameters come from `resolve_snr_preset(acoustic_short,-6,clean_assumptions)`.
The source emits three complete physical intervals, so recurring marker 1 is
inside a continuing transmission. Signal is clean rather than echoed; exact
epoch/clock and the same richer 11-tap observed-support model remain private
component inputs. The native sampled tail is actually present to support the
last payload estimate's prospective window. It is never taken as a successful
completion event in this component check.

Body recoverability uses actual `SsbLocalFir::estimate`, native `StreamDecoder`
and integrity-validated cycle feedback. Each decoded protected cycle is compared
bit-for-bit with a matched noiseless codec oracle from **the exact emitted
physical bits**, source and deterministic salt. No source result is exposed:
both decoders call `finish(false)`, and the probe asserts that physical-end and
public result remain unset. Exact protected cycles establish body recoverability
within this oracle component scope without manufacturing physical completion.

Two setup shortcomings were preserved and repaired before the final noisy
challenge was assessed. The first wrapper retained 1000-baud frontend 880/8
after changing the waveform; its initial -9 scores 0.578807 white/0.318081 AR(1)
and unsuccessful body recovery are not the requested canonical-frontend result.
Correcting frontend geometry, a noiseless prerequisite then validated 2/3 cycles
with zero hard errors and no failed frames but lacked enough finite input for
the last fit; the noisy canonical cases were **not executed** in that attempt.
Adding actually sampled native tail support repaired that input-availability
issue. These were wrapper setup failures, not evidence that native noiseless
recovery fails or a reason to relax the body criterion.

The final noiseless prerequisite recovered 3/3 protected cycles exactly, all
three fits present/committed, zero hard errors, zero failed frames/cycles. It
therefore validates this component entry point and matched oracle. Final scores:

| Input | Marker T | T<=0.40 | Exact validated cycles | Native body outcome |
| --- | ---: | --- | ---: | --- |
| Noiseless prerequisite | 0.999999999914 | no | 3/3 | All protected bits exact;0 harderrors |
| White, -9 dB reference | 0.596323055940 | no | 0/3 | Three fits present; first LDPC frame fails, bootstrap stops codec;1863 hard errors |
| AR(1), -9 dB reference | 0.334793343826 | yes | 0/3 | First native FIR presence check rejects body;2048 erasure soft bits; one failed frame |

Native minimum retained fraction 0.220039956287, nuisance rank 174 and channel
rank 22 are identical across these three inputs. The AR(1) case reproduces a
**continuing signal with a low absence statistic**, as the theoretical concern
predicted. It does **not** establish recoverable-body false absence: body
recovery failed, and its first soft body was erased by the native presence
guard. That rejection is not a measurement of the FEC's inherent sensitivity
if a different estimator supplied useful soft bits. The white body also failed
in this one lower-SNR sample. No further campaign was expanded from this failed
body check; broader sensitivity and rare-event claims remain unqualified.

Command: `/tmp/fast_marker_null_screen --sensitivity-challenge --cutoff .40`.
The source and executable changed only to add the bounded challenge and its
explicit setup prerequisites; original calibration and holdouts were not rerun
or relabeled. The native archive remained
`96f04cd544bab377699afb4eaa63bae1a6bc3c419ebada77a84901a5981575c9`.
Temporary raw rows preserve the initial setup attempts and final result in
`local-evidence/fast-marker-null-sensitivity-040*.txt` until this sensitivity
question and receiver integration are resolved.
Final challenge reproducer source SHA-256:
`13f42bc42588ae65b3c1aac2a4cb8932e9c89a36d44847e03077d1961ced306e`;
executable SHA-256:
`5f87d4f736a093be6cfc7ec75f19e9bf6069f1d9ef6f73ada1fc43dc6c26ea1f`.

## Canonical strong/weak/resumed continuation regression

The coordinator next assigned an actual operating-path discriminator, separate
from the oracle component screen. Its new source is
[`fast_quiet_continuation_contract.cpp`](../../_appraisal/algorithms-fastModem/fast_quiet_continuation_contract.cpp).
It uses canonical native `Receiver`, production codec/`Transmitter`, actual
acquisition/model selection, and an uncompressed fixed 1024-byte source. No
synthetic acquisition lock, atom list or 0.001 regularization prior enters this
test. Every integrity-validated receipt is compared with the exact emitted
protected bits. The codec oracle remains unfinalized; no received length or
content selects phase timing, DSP geometry, allocation or physical completion.

The predeclared seed 431 stationary AR(1) sequence is scaled to **nominal**
20 dB reference SNR for the first two source intervals, -9 dB for the next four,
and 20 dB for the remaining six. The sequence and source/salt are fixed. Phase
boundaries are public symbol-calendar centers from locally configured geometry.
The receiver receives every sample continuously. Actual quiet is supplied only
after the complete causal waveform; EOF itself is explicitly insufficient.
The test requires no physical completion during any live sample, processing of
resumed protected cycles at their original ordinals, and completion from actual
quiet. FEC holes may leave the whole source incomplete and are never absence.
Noise levels again use `amplitude^2/2` and the exact 17500-Hz nominal reference
integral; instantaneous signal power, especially with echo, need not equal the
nominal label.

The new native archive includes candidate 0.40 and the explicit 384 ms body-unit
observation bound. Two discriminators were authorized, the second before its
execution after the first revealed a narrower actual model:

| Case | Actual acquired route | Weak live span | Result |
| --- | --- | ---: | --- |
| Default clean -6 preset, 920.146126747 baud | `delay-doppler-sc`, local FIR 1 tap | 7.51185416667 s | Pass within this case: no live quiet/completion, four failed coding cycles retained, six resumed cycles exact, final scored quiet 6.197625 s |
| Established clean -3 preset, 1000 baud; physical echo 0.3 at 240 ticks/5 ms | `delay-doppler-sc`, local FIR 12 taps | 6.912 s | **Fail: premature physical completion during the weak continuing waveform** |

The first case had no joint-marker tests during weak audio because its body
remained predictively present despite FEC damage. It therefore did not bound
the multipath bank's low-T risk. Joint-marker tests/nulls were 4/4 only in actual
quiet. All 12 ordinal positions were preserved;8 cycles validated, 4 failed, and
all 6 resumed cycles were exact. The whole-file result correctly remained absent
because of interior holes. Receiver workspace peak 52,572,144 B.

For the single approved 1000-baud echo discriminator, spread assumptions remain
explicitly clean (delay 0/Doppler 0), while the physical acoustic echo is an
existing acoustic-concession fixture. The canonical factory acquires its real
two-path support rather than forcing an alternate decoder. Actual acquired
support used 12 taps, not the component bank's synthetic 11. Strong-prefix output
confirmed acquisition and a validated bootstrap. Weak audio starts at local
input tick 265728 (5.536 s) and continues through 597504 (12.448 s). The complete
causal waveform does not end until 1096897 samples (22.8520208 s).

The receiver nevertheless declared physical completion at input tick 561174
(**11.691125 s**) during the weak continuing phase, before resumption. It had
accumulated 6.0845 s of scored quiet, with only 2 source intervals processed and
validated. Zero failed frames at this point does not establish body recovery:
the weak intervals had not been emitted; later hole flushing/resumption was
never reached because physical completion stopped the path. Exact counters:

- joint-marker tests/nulls/unobservable 4/4/0; lastT 0.391700613411;
- last minimum retained fraction 0.216263493318;
- absent units 4, no-detection units 14, unscored 0, coherent vetoes 0;
- all 14 body no-detection units received calibrated low-power credit;
- frozen low-power ceiling 0.174795502454;
- receiver workspace peak 59,323,744 B.

This **directly falsifies the frozen candidate's continuation safety in a
canonical acquired multipath case**, beyond the earlier oracle score concern.
The test stops at the first premature-completion assertion, preserving strong
resumption/final quiet as **unexecuted** for this failing case. It does not
weaken those required checks or count failure to decode as physical absence.
There was no threshold or shape sweep following the failure. Production repair
and a matched rerun remain required before this path can be accepted.

Read-only causal inspection identifies the relevant decision: after a low-T
marker, `SsbLowPowerQuiet::calibrate_marker_null()` replaces its hard power cap
and ceiling with three times power measured in that marker core. A continuing
weak marker can therefore seed a high noise-plus-signal ceiling, under which
subsequent continuing body units receive low-power credit. The observed trace
is consistent with this mechanism; a reliable fix needs an independently
supported absence/noise argument, rather than treating these finite noise-bank
holdouts as a universal certificate.

Provenance for these operating checks:

- Native archive SHA-256:
  `41d52cd1261dcfab2bc173597df4c374bd349cd39f066d2948be201d96261440`.
- Executed regression source SHA-256:
  `fcd265546eee710686d33fe1ac4c3635fb8935fba52c83f76020c1129be81a17`.
- Executable supporting both invocations and per-phase backend labels:
  `0e6e78dc85eda8890f329fd7963c1ccb1576b45af682114f1036de252c0733cf`.
- Initial default-only executable before adding backend labels/echo mode:
  `de90930d91a03362dc2fc75e95446bfb43ac8bfbd8341f82609e40d9c519272a`.
  The identical default input was repeated once solely to close the missing
  actual-backend provenance, and passed identically.

Commands are `/tmp/fast_quiet_continuation_contract` and
`/tmp/fast_quiet_continuation_contract --modeled-echo`. These use the same native
link command above, substituting this regression source/executable. No central
archive mutation happened during either measurement. Runtime of the repeated
default was 4.36 s for 31.08 s of supplied audio on the 5650 U, but concurrent work and
this one favorable acquired shape make that descriptive only, **not a receiver
capacity qualification**. The failed echo case was stopped at its causal
failure and its full runtime was not measured.

Temporary operating traces are
`local-evidence/fast-quiet-continuation-040*.txt`; keep them until the concrete
premature-completion regression is repaired and all skipped checks execute.
Their safety finding and provenance remain research material thereafter.

After these executions, an explicit **experimental route-coverage** assertion
was added for `--modeled-echo`: the actual canonical backend must be modeled
local FIR with at least 11 acquired taps. It prevents a future backend change
from silently making this particular risk discriminator a different route test;
it is not a user requirement to retain that DSP family. The recorded acquired
12 tap trace satisfies this predicate, but the source including that new
assertion has not yet been rerun. Its source SHA-256 is
`0544f40ad3b65b187af47918026c04506ee016962e73b3e3984a8f5fb80a28cb`.
The next matched production-repair rerun must execute this current source and
all previously skipped resumption/quiet assertions.

Independent review also clarified the component metadata: every synthetic bank
and body challenge supplies `public_holdout_nmse=0.001` as a near-noiseless
regularization prior, and all SNR labels are nominal rather than measurements
of faded/echoed signal power. These disclosures are now explicit above and in
the component source's emitted metadata. No component campaign or holdout was
rerun to make those documentation/metadata corrections.

## Geometry-normalized excess: original calibration only

After the canonical 0.40 failure, the coordinator approved a new discriminator
with no channel-specific cutoff constants. The production component now
computes `Z=(T-q)/(1-T)`, where `q` is an exact **ratio of noise-energy traces**
for the actual finite native frontend and current public marker geometry under
white real-input noise. It is **not** `E[T]`, nor a proven null quantile/CFAR
normalization. If `C` is the native filtered-noise covariance normalized to
unit diagonal, `U` the nuisance span and `K=span(Q_U A)` the known-marker
channel span after nuisance projection, then

`q = tr(P_K C) / tr(Q_U C)`,
`kappa = tr(Q_U C) / tr(C)`, `Q_U=I-P_U`.

Because `K` lies in the orthogonal complement of `U`, the numerator can also
be written with nuisance projection on both sides of `C`. Native trace
validation rejects invalid/nonfinite or degenerate geometry; such a result is
unobservable rather than an absent certificate. The source contains these
calculations; the measured constants below are outputs of these particular
synthetic banks, **not per-family constants to copy into production**. Actual
acquired support/timing/frequency can give different traces. In particular the
canonical failure selected 12 rather than 11 taps.

Only the original **421/423 calibration cases** were recomputed: 32 native
component observations, the same exact inputs/nominal SNR/source/synthetic
atoms/0.001 regularization prior as above. No 424/427 samples were inspected for
the new rule. Those seeds have already been seen and cannot be called fresh
holdouts for Z; the CLI keeps the Z seed pair separate from that seen pair. No 431 replay or cutoff
sweep was run. A common cutoff and fresh seeds must be frozen by the
coordinator before a new holdout test. The prior raw-T canonical failure stays
a required regression, not a fresh holdout.

| Synthetic bank | Native q | Native kappa | Noise Z range, 421/423 | Continuing Z minimum |
| --- | ---: | ---: | ---: | ---: |
| SSB25 | 0.326242193446 | 0.504798702896 | -0.119701063785..0.0915806623824 | 21.593158442 (20 dB Gaussian) |
| Acoustic 11 | 0.0950028414271 | 0.723465207904 | -0.0178227825778..0.0224364299241 | 0.765498156179 (-6 dB clean AR(1)) |

All T values matched the prior calibration to their printed precision; ranks,
minimum retained energies and inputs were unchanged. The noise laws include
AR(1) as a challenge despite q using the explicit white-input reference. The
result is a finite score separation, not proof that the same reference
normalizes every colored/interfering noise process.

| Bank/control | Nominal reference SNR | Noise | Z, seed 421 | Z, seed 423 |
| --- | ---: | --- | ---: | ---: |
| SSB noise only | — | white | -0.110753342282 | 0.0793290702198 |
| SSB noise only | — | AR(1) | -0.119701063785 | 0.0915806623824 |
| SSB clean | 20 | white | 90.887877747 | 102.638626604 |
| SSB Gaussian 1 Hz /2 ms | 20 | white | 21.6605141416 | 49.8465912424 |
| SSB clean | 20 | AR(1) | 91.1492489212 | 104.320252691 |
| SSB Gaussian 1 Hz /2 ms | 20 | AR(1) | 21.593158442 | 50.4938040649 |
| Acoustic noise only | — | white | -0.0178227825778 | 0.0224364299241 |
| Acoustic noise only | — | AR(1) | -0.015341973532 | 0.0204089318501 |
| Acoustic clean | -3 | white | 5.32102703688 | 5.32504575214 |
| Acoustic echo 0.3 /5 ms | -3 | white | 5.91436579587 | 6.05734337698 |
| Acoustic clean | -3 | AR(1) | 1.52311222559 | 1.54291593628 |
| Acoustic echo 0.3 /5 ms | -3 | AR(1) | 1.68273463519 | 1.7919691877 |
| Acoustic clean | -6 | white | 2.68927563061 | 2.62985862237 |
| Acoustic echo 0.3 /5 ms | -6 | white | 2.99240998367 | 3.0233008195 |
| Acoustic clean | -6 | AR(1) | 0.765498156179 | 0.768686985103 |
| Acoustic echo 0.3 /5 ms | -6 | AR(1) | 0.844893566972 | 0.909075729373 |

The q calibration executable linked the owner's exact Release production
replacement objects **before** the previous native archives. This avoids the
old `SsbMarkerNullEvidence` return-layout ABI: new headers must not be linked
against that old archive alone. It is still a production-component measurement,
not a rebuilt/full-receiver qualification. Exact identities:

- Screen source SHA-256
  `14a1ac7ee17a1a6caa810526b0c884c2caf012599f32c5751efe44bab75fbddd`.
- Executable `/tmp/fast_marker_null_screen_q`
  `65eac50e775bccc085dcdad684c9d87c5d3918ab5d19b66da946e3a327294358`.
- `/tmp/fast-q-local-fir.o`
  `ab4f56f2649c67ae5a70c49646fd46b2e62a3c10176d79dc2fb31ac0732364ae`.
- `/tmp/fast-q-frontend.o`
  `32e1ebf38ee18e3cd9532148ede0824acea1b6135c4448202a80993423d02d9e`.
- `/tmp/fast-projection-dual-inverse-release.o`
  `81054a179d55611ddf1402c62de8fa0f80795dcd7ac757ca49a8627b2e4c1aad`.
- Remaining archive
  `41d52cd1261dcfab2bc173597df4c374bd349cd39f066d2948be201d96261440`.

The link command is the previous native command with those three object paths
between the source and output/archive arguments. Run command:
`/tmp/fast_marker_null_screen_q --phase calibration --statistic Z`. All 32
observations completed with process exit 0. The owner's separate performance
run finished before calibration began, and the owner was notified on batch
completion. Diagnostic costs are not complete-receiver throughput.

Temporary full rows: `local-evidence/fast-marker-null-q-calibration.txt`. Keep
this output and the matching objects while cutoff/fresh holdouts and the
canonical continuation repair remain unresolved; distill final outcomes here
before removing redundant outputs. The original 0.55/0.40 failures and seen
holdout boundaries remain preserved.

## Frozen Z 0.15: fresh 433/439 component holdouts

After the original calibration and a separate actual-v6 theoretical check,
the coordinator froze **Z<=0.15** as the next candidate, then explicitly chose
new seeds **433 and 439** before either was inspected. This was authorization
for a bounded discriminator, **not acceptance of a physical-completion policy**.
In particular it does not claim protection for an arbitrary 0 dB weak channel
direction. The owner handles that separate body-recoverability discriminator.
The seen 424/427 pair was not reused as fresh evidence, and the known 431 canonical
failure remains a regression. There was no cutoff retuning from these results.

The owner's numerical-guard object was used after the owner reported passing
public-API controls for literal zero, NaN, Inf, underflow, overflow and ordinary
finite input. The guards leave the finite calibration geometry unchanged.
All 32 predeclared holdout observations executed: 8/8 noise observations classified
absent, 24/24 continuing observations did not. All were observable. This is
finite oracle-component separation with the same disclosed synthetic
atoms/timing/clock/regularization prior; it is not a probability or full receiver
qualification. Actual acquired 431 continuation still needs a consistent
rebuilt library and a matched run before its failure can be called repaired.

| Bank/control | Nominal reference SNR | Noise | Z, seed 433 | Z, seed 439 |
| --- | ---: | --- | ---: | ---: |
| SSB25 noise only | — | white | -0.0596872795463 | -0.0419609151033 |
| SSB25 noise only | — | AR(1) | -0.0548375738678 | -0.0500902218424 |
| SSB25 clean | 20 | white | 93.1669114031 | 93.597283937 |
| SSB25 Gaussian 1 Hz / 2 ms | 20 | white | 131.893046855 | 44.3304458384 |
| SSB25 clean | 20 | AR(1) | 93.2877616773 | 94.1984738179 |
| SSB25 Gaussian 1 Hz / 2 ms | 20 | AR(1) | 132.345807326 | 44.1583387215 |
| Acoustic 11 noise only | — | white | -0.00752144766727 | -0.0200765073839 |
| Acoustic 11 noise only | — | AR(1) | -0.0060876039015 | -0.0179962985116 |
| Acoustic 11 clean | -3 | white | 4.72802473003 | 5.01196732798 |
| Acoustic 11 echo 0.3 / 5 ms | -3 | white | 5.16022883025 | 5.5628484601 |
| Acoustic 11 clean | -3 | AR(1) | 1.29581400678 | 1.37862852773 |
| Acoustic 11 echo 0.3 / 5 ms | -3 | AR(1) | 1.39125164287 | 1.53245224843 |
| Acoustic 11 clean | -6 | white | 2.32681836394 | 2.5109547682 |
| Acoustic 11 echo 0.3 / 5 ms | -6 | white | 2.52180026378 | 2.78851663129 |
| Acoustic 11 clean | -6 | AR(1) | 0.620739578997 | 0.676083241827 |
| Acoustic 11 echo 0.3 / 5 ms | -6 | AR(1) | 0.65616179652 | 0.752861329092 |

SSB noise Z ranged -0.0596872795463..-0.0419609151033; acoustic noise ranged
-0.0200765073839..-0.0060876039015. The smallest continuing Z was 0.620739578997
(acoustic clean, -6 dB, AR(1)); its echo control minimum was 0.656161796520. SSB
Gaussian controls were at least 44.1583387215. The q/kappa values, ranks and
retained direction energies were unchanged from the original calibration.

Command: `/tmp/fast_marker_null_screen_z015 --phase holdout --statistic Z --cutoff .15`.
Only the local-FIR replacement object changed relative to q calibration:

- Guarded object `/tmp/fast-q-local-fir-numerical.o` SHA-256
  `92e673c2680552bbabde88a046e1002e6024aed5292283c548a2b16266109ee2`.
- Executable SHA-256
  `51feca1af468b7d33c1d8009f576c8fad5b9f4672921038e65cb50acd9b91087`.
- Frontend object
  `32e1ebf38ee18e3cd9532148ede0824acea1b6135c4448202a80993423d02d9e`.
- Projection object
  `81054a179d55611ddf1402c62de8fa0f80795dcd7ac757ca49a8627b2e4c1aad`.
- Remaining archive
  `41d52cd1261dcfab2bc173597df4c374bd349cd39f066d2948be201d96261440`.

This mixed-object link is **component-only**. The owner separately added q/Z
fields to quiet diagnostics/progress, changing the complete receiver's return
layouts. A canonical `Receiver` must wait for a consistently rebuilt archive;
these replacement objects plus old caller objects cannot qualify it. The
component batch exited 0, and the owner was notified before subsequent timing
work. Full rows remain in
`local-evidence/fast-marker-null-z015-holdout-433-439.txt` for this unresolved
qualification purpose. Original 0.55/0.40 failures are preserved above.
Fresh-holdout screen source SHA-256:
`16506332ddc46b44a12272ea6d6e5eb621f9beccdb08eddb40eed1b83ce1373a`.

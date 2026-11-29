# Clean short-QAM timing and premature completion

Native diagnosis, 29 November 2026. These cases declare and inject **None** for
delay, Doppler and selective AM. They are permitted clean-channel checks under
the [diffuse-FSK policy](fast-diffuse-fsk-policy.md); they provide no QAM spread
qualification. Physical completion must remain independent of FEC success or
received source lengths.

## Original failure and causal question

The unchanged short-acoustic −3 dB preset uses 1,000 baud QPSK, LDPC 2/3 with
1,944-bit frames, depth one, 32 data symbols between sixteen-symbol pilots,
and a 192-symbol marker each interval. SNR is referenced to the original
17.5 kHz channel; occupied bandwidth is 1.2 kHz, giving approximately 8.64 dB
nominal in-band SNR. The test adds stationary white PCM noise after +100 ppm
resampling. The keyed, incompressible 2.5 KiB attachment uses source seed
`0x61327368`, deterministic encoder seed `0x73686f7274617564`, and noise seed
7104. The short public text control uses noise seed 7101.

The broad clean Fast run passed 59/64 cases and failed five. Two belong to
this diagnosis: the long keyed attachment declared physical completion during
continuing audio, while the short text decoded correctly but exceeded an
obsolete workspace assertion. Other failures have separate owners; that run
is not a complete pass.

The targeted diagnostic reproduced the keyed failure after 1,328,306 supplied
samples of 3,669,659 continuing samples. Eight intervals had been emitted,
with no emitted erasure. The last predictive payload aperture was
`[681584,776536)`; the final false quiet run was `[1022888,1327040)`.
There were 25 absent public units, nine `no_detection` units, seven joint
marker tests and three joint nulls. The last marker had `T=0.0416892`,
`q=0.00817071`, `Z=0.0349767`. A small marker score therefore did not prove
physical absence when its timing model had become stale.

Both the long failing case and the short successful case selected the local
FIR with **one tap** and accepted an acquisition clock ratio of **−70 ppm**.
The actual source-clock ratio for the +100 ppm resampled fixture is
`1/(1+100e-6)-1 = −99.990001 ppm`. A constant ratio error of 29.990001 ppm
accumulates about 0.48 symbol at 1,000 baud after sixteen seconds. This is a
timing-error calculation, not by itself proof that the error caused completion.

Source inspection found that this local model changes gain estimates using
public pilots, but its clock/phase refinement requires protected coding cycles
of at least eight intervals. A depth-one short cycle contains one interval and
never enters that mechanism. The sparse equalizer has a separate public-pilot
timing proposal, but the selected local model does not retain that decoder.
Changing the test callback type or substituting a favorable preset would not
resolve this missing timing behavior.

The first instrumented diagnostic binary (before the additional clock field) was
`3034fb6140cd7bca5a861127e6167fba1f1ad1b1687b9cb195804c07f005f0e6`;
its linked Fast archive was
`fb63603bb3d627480d22bb986992caf765af0eeaf2189e41d515b39bce908032`.
The initial non-instrumented failure binary was
`feed4f8df08576f570c76d8e9b2b2fe794518613c98a125125837683e27cd964`.
The parent task retains command output in `local-evidence/fast-short-minus3-diagnosis.txt`
and `local-evidence/fast-clean-repairs-clock-diagnosis.txt` while the defect is
being repaired.

## Private clock oracle discriminator

A temporary appraisal wrapper reuses the exact existing keyed fixture, source,
sample generation, seed, decoder and completion assertions. It changes only
the privately accepted acquisition clock to the exact source ratio, shifting
the epoch to preserve the original first public-marker anchor. This isolates
clock slope from waveform/channel changes. The temporary compile-time hook
and wrapper must be removed after the causal finding is recorded; no oracle
clock may enter the operating receiver.

The exact-clock discriminator passed the unchanged fixture: all 43 intervals,
zero erasures and zero failed LDPC frames, with 171 hard-sign errors and 113
corrected bits. It released the exact original 2,560-byte keyed source only
after scored physical quiet. Completion consumed 3,963,684 of the 3,969,659
provided samples, after the 3,669,659-sample continuing signal. Its accepted
quiet run was `[3671032,3963112)`, and the last predictive payload aperture
was `[3584928,3679888)`. Correcting only the private slope while preserving the
public anchor therefore removed this failure; no channel or threshold change
was necessary for that causal control.

The oracle was a causal discriminator, not a supported receiver route or
reception qualification. The executed binary SHA-256 was
`98e1ced82b76726477c7dbf4967c7585a6091f5b657d83f1775ad937805f012b`;
the wrapper source SHA-256 was
`7ffce0f2f0f87acc3d3b38d067045c15f76585d0ccf6f8bed9db9dce5a0d42b5`.
The recorded command was
`timeout 120s build/dev/fast_clean_clock_oracle --snr=-3 keyed_attachment_no_spread`
and exited zero. The wrapper itself fixes this same fixture and SNR; it does
not select arbitrary channel tests from arguments. After the production
marker-based repair passed the original complete case, the temporary wrapper
and compile-time lock hook were removed. The parent removes the temporary
target, binary and object; these findings and hashes remain retained.
Fresh positive public timing evidence, independently held-out validation,
fixed local geometry and complete six-second quiet coverage remain required.
No threshold adjustment or failed FEC can replace them.

## Candidate public timing and absence guard

The first production candidate passed the original long keyed failure, but
general acceptance and subsequent coverage repairs remain open. It refits
the local FIR gains on fixed public fit groups, selects phase proposals using
public word 3, and validates them on the later FIR-disjoint word 7. Candidate
and baseline use the same physical observation rows. A current-frame public
seed permits the same refiner to serve the sparse receiver's quiet shadow;
it does not require a local DATA commit or coding-cycle feedback.

The phase search expands at compatible boundaries and has explicit trial and
span bounds. Its anchor interval contains every tested hypothesis passing both
public checks, with separately stated mesh, pulse-cache and within-word timing
allowances. A rolling rate estimate centers later work and reanchors phase;
it does not reduce the admitted absolute clock range. Geometry changes clear
the old marker-null cache and quiet continuity. Missing support or exhausted
coverage cannot create an anchor or successful completion.

Public refinement is attempted before payload/early quiet work whenever its
aperture is available. An unavailable refinement does not force the receiver
to wait for a whole interval: it can use the previous anchor and the full
propagated timing family. Before any joint-marker null or calibrated low-power
conversion receives quiet credit, the candidate evaluates the public-word
family across the full admitted clock hull, including its endpoints. Strong
fragments are retained independently of the coherence winner. Missing input,
unscored hypotheses or unsupported work bounds block quiet credit.

The 1/8-symbol quiet mesh and the public-search allowances are **engineering
candidates**, not an exact continuum certificate. Native phase-cell midpoint,
both-clock-sign, genuine one-interval noise-tail and computational-cost checks
remain required. In particular, a within-word coordinate bound alone does not
bound the filtered pulse or interpolation norm error. No result from the
private clock oracle qualifies these new algorithms.

The first candidate's immutable executable
`1455ac27305e1d772cc965eb517cfea2520f622f008388f4eb21381f3b6fa91a`
passed all 43 intervals of the original 2,560-byte keyed fixture, with zero
erasures or failed LDPC frames, 182 hard errors and 121 corrected bits. It
consumed 3,963,684 samples and accepted quiet `[3671032,3963120)`, with exact
source completion and authentication. There were 47 public timing checks,
41 geometry updates, 40 rate updates and 18 timing-family checks; none of the
family checks blocked that particular noise tail. The final public clock
point estimate was −103.669 ppm. This estimate remains a search center; the
quiet family continued using the full admitted clock interval. Its observed
peak was 199,961,888 bytes including the 24-lane pool's 23 helper stacks.
The receipt is `local-evidence/fast-clean-clock-repair-first.txt`.

That execution used the original body-group public refiner and preceded the
later marker-based refiner and quiet-only sparse-shadow integration. It is a
pass of that specific candidate and case, not a pass of those subsequent edits.
The independent review then identified a direct sparse route that could omit
the family guard. Missing quiet support now blocks credit; an explicit
public-only local model is being integrated to preserve DATA backends with
fewer body groups or admitted narrow shaping. The marker-based refiner retains
nine public sixteen-symbol groups with independent fit/selection/validation;
the original DATA model-selection holdout remains separate. Its first
contiguous-word layout failed the public-only component check before any DATA
commit. The final fit word's padded source-coordinate rows `[124,148)`
overlapped held-out word 7's `[112,128)`. The existing disjoint-row helper
correctly rejected that fit, leaving no gain knot after word 7; its held-out
score was unavailable for every phase proposal. A group-count assumption
therefore did not establish a usable public timing aperture.

The correction keeps held-out words 3 and 7 and moves the final fit from source
word 8 to word 9, `[144,160)`. Its padded rows `[140,164)` no longer overlap word
7. The unchanged helper then applies the exact separation of more than twice
the frontend FIR radius between actual fit and score centers. An additional
preflight requires available fit knots on both sides of each held-out word.
The marker route requires at least 160 public symbols; otherwise the existing
body route needs at least nine groups. Quiet-only eligibility reflects that
requirement. If a 160-symbol marker ends before padded fitting rows do, the
finite pulse basis still enumerates every neighboring source symbol: only
public symbols are labeled known, and neighboring DATA remains
explicit nuisance columns. The actual 192/256-symbol markers have additional
public context. The corrected four-interval component now passes, as recorded
below; broader receiver qualification remains open.

The failed component executable was
`da0724819c3d04ed2ef96613248c2be4f51d34a5b25d3c66bdbb501e94a6b946`,
linked to Fast archive
`29aa5bbc02cf8cf075e9e927c114da201cfaaa1fad9fb61a56de496cb61eceb4`.
It passed the positive and negative 300 ppm phase-cell midpoint controls and
the same-PCM frozen-clock control at ordinal 15 (both baseline groups absent,
exact-clock and full-family controls present), then failed the public-only
refiner with 254 cumulative assertions. The receipt is
`local-evidence/fast-clean-timing-components-first.txt`. Those earlier strata
remain passes of that immutable candidate; later strata were not executed.

The corrected marker/CFO-coordinate candidate then passed the separate
public-only refiner (21 assertions), genuine stationary-noise tail (13), and
exhaustion/incomplete-input contract (10). All four active ordinals produced
anchors without any DATA commit. Absolute evaluator timing errors were
`0.009760`, `0.009040`, `0.007243`, and `0.009222` symbols, within the respective
retained half-widths `0.446215`, `0.441437`, `0.445518`, and `0.477565` symbols.
The first ordinal retained its original geometry; later ordinals made phase
updates. A noise-only later ordinal did not refresh the public anchor, and
both its marker and body units were absent under the baseline and family
scorers. This is one deterministic draw per stratum, not a probability estimate.

Those component passes used executable
`ca44feab87659517a3cba64f8b67d408902789e0064c052d148c8b31f4f5009c`
and Fast archive
`9a5f086df53d9939da606e7cbe68c16d103879ebb37749e2cdc3685716319c5f`.
The receipts are `local-evidence/fast-clean-public-refiner-repair.txt`,
`local-evidence/fast-clean-noise-tail-first.txt`, and
`local-evidence/fast-clean-timing-exhaustion.txt`. The fixture's common carrier
is only approximately −0.18 Hz; these passes do not qualify larger oscillator
uncertainty. The phase-cell/frozen-clock strata need their affected subset
repeated after the coordinate change. Complete-receiver holdouts and the
frequency-coverage limitation below remain open.

The same marker/CFO-coordinate candidate also passed the original complete
43-interval keyed attachment case. It returned the exact 2,560-byte source,
with 184 hard-sign errors, 116 corrected bits, zero failed frames and zero
erased intervals. Physical completion again consumed 3,963,684 samples and
accepted quiet `[3671032,3963120)`. There were 41 public timing updates,
40 rate updates and 18 family checks; the final clock point was approximately
−103 ppm. Its executable was
`2583fbdc2df754b8698ee6aabe1308962d84d1c7175660cfe54f3c88f3ee46a1`,
with the same `9a5f086d…319c5f` Fast archive. The receipts are
`local-evidence/fast-clean-clock-marker-repair.txt` and its `-time.txt` file.
The process took 38.061 seconds wall time, 51.762 user seconds and 14.594
system seconds for 82.665 seconds of supplied audio. This bounded case result
does not establish general hardware capacity. Its measured peak was
199,961,888 bytes including the started pool stacks. It predates the separate
rate-cache/shared-reservation accounting correction, which still requires a
consistent build and final memory check.

Timing-only scoring also now removes the acquired common carrier center by
the exact unitary coordinate change `y'(t)=exp(-i 2 pi fc t/Fs)y(t)`. The
trial pulse cache uses that same center, borrowed gains rotate at their own
knot ticks, and acquisition priors use residual frequency `f_atom-fc`.
Accepted DATA geometry retains its original unrotated samples and zero-center
pulse cache. The copied observation span and concurrent carrier caches are
charged to scratch. A carrier center is a point estimate, not a bound on
remaining frequency uncertainty; this coordinate correction does not qualify
all admitted carrier hypotheses, pulse mismatch, or the continuum between
timing mesh nodes. Nonzero common oscillator-offset controls and independent
review remain required, without adding any diffuse channel spread.
The independent strategy review further requires quiet to cover the full
admitted common-frequency interval, translated into the centered coordinates,
unless a public frequency-search receipt retains all compatible cells with
covered native score variation across each cell. A successful phase-only
public match at the chosen carrier center cannot shrink that interval. Such
a receipt may narrow later work only under its stated validation and mismatch
conditions; a winner, estimated sigma, or chosen frequency mesh spacing alone
is insufficient. This frequency-coverage integration remains open, so the
current timing-only family cannot establish general quiet authorization for
every admitted common oscillator offset.
The subsequent [actual native frequency-cell calculation](fast-local-fir-frequency-cells.md)
passed 5,364 finite-matrix assertions. A 0.18 Hz cell had a usable sufficient
bound, while 30/100/280 Hz cells remained unresolved by that first bound.
At 100 and 280 Hz, an exact native public template could have strong matched
coherence while the single center score was below the absence threshold.
This confirms a concrete point-frequency blind spot; it is not merely a
failure of the sufficient bound. The clean 1,000-baud path actually retains
an absolute admitted ±280 Hz search even when its requested assumptions are
zero, so ±0.18 Hz is not a substitute for its coverage contract. Recomputing
a complete nuisance factor for roughly 1,556 such tiny frequency charts,
before the timing/word/tap families, is not an accepted computational solution.
The factor-reuse/continuum adapter remains under investigation. That initial
calculation covers static singleton templates, not arbitrary affine multipath
mixtures, and it does not certify native numerical roundoff or the timing
continuum.

## Workspace accounting correction

The successful short text reported 199,655,344 bytes of complete receiver
workspace. Its numerical pool admitted 24 lanes and had started 23 helpers;
its actual reserved pool charge was 193,038,912 bytes, principally native
helper stacks. Subtracting that charge leaves 6,616,432 bytes of observed
non-pool workspace. The original 64 MiB modeled-DSP bound remains; the test
now accounts for the actual pool reservation separately and checks helpers
against the resolved receiver budget. This does not replace a DSP limit with
an arbitrary larger machine-independent number.

The separately reported 218,184,485-byte **shared admission reservation** is
not an allocated buffer or the measured live peak. It conservatively sums
future history, maximum local FIR windows/feedback/caches/QR preparation and
the sparse decoder's larger possible serial work before admitting workers.
Several constituent maxima cannot coexist, and this one-tap execution did not
reach them. Live workspace charges include the pool and each numerical
stage's temporary peak; the test subtracts only the actual pool reservation,
never this conservative admission bound. The corrected short-text workspace
check passed in the clock-diagnostic rerun.

The later public timing change additionally reserves one bounded centered
observation copy, three possibly coexisting carrier/rate/DATA-coordinate
pulse caches, cache-construction scratch, and public-selection metadata in
the shared admission bound. Actual rate-evaluation telemetry adds the live
rate cache to numerical scratch rather than taking their maximum. These are
simultaneous ownership charges, not increased acceptance limits. The nested
optional winner state was simplified to value-initialized selection fields;
a targeted GCC 14.2 optimized object compile with `-Wall -Wextra
-Wmaybe-uninitialized` then emitted no warnings. That compile performed zero
waveform assertions; the accounting/selection edit still needs the central
build and relevant runtime check.

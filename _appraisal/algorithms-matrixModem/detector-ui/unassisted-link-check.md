# Unassisted milliwatt HF link check

This is a configured-calendar test of the native Matrix FSK receiver used by
the detector prototype. It exercises the full public 352-position grid and
the Automatic receiver strategy. Helper, the auxiliary carrier and transmitted
cover are off. Each emitted tone uses the entire selected transmit power.
The receiver has the assigned word epoch, timebase, nominal carrier, and
channel-family delay and spread. The simulations do not provide the
instantaneous complex gains of the diffuse paths to the detector.

## Link budget and selected cases

The scenarios use 150 dB **net** loss from the transmit to the receive input
reference plane. This includes any assumed antenna gains and feed losses.
Compute received FSK power as `10 log10(P_mW) − 150 dBm`, then subtract
the separately specified receiver input noise density for `C/N₀` in dB-Hz.
Add `10 log10(10.24)` to set the simulator's nominal 64-tone block
`E/N₀`. This is a before-fading power reference. The simulator does not
load a specific path's atmospheric noise, impulsive interference, ionospheric
availability or antenna pattern. The two densities are illustrative quiet
and noisier receiver inputs. [HF link-budget interpretation](../../../_ref/algorithms-matrixModem/fsk-weak-link-sensitivity.md#milliwatt-budgets)

Flat uses unit gain and AWGN. Moderate and Disturbed use continuously evolving
independent equal-mean-power rays with the respective simulation settings
of 0.5 Hz full Doppler width and 1 ms differential delay, and 1 Hz full
width and 2 ms delay. Noise is independent complex AWGN in all cases.

| Path | Transmit power | Input noise density | C/N₀ | Copies | FSK transmission per word |
| --- | ---: | ---: | ---: | ---: | ---: |
| Moderate | 100 mW | −140 dBm/Hz | +10.00 dB-Hz | 2 | 10.24 s |
| Disturbed | 100 mW | −130 dBm/Hz | 0.00 dB-Hz | 8 | 40.96 s |
| Moderate | 10 mW | −140 dBm/Hz | 0.00 dB-Hz | 8 | 40.96 s |
| Flat | 2 mW | −140 dBm/Hz | −6.99 dB-Hz | 32 | 163.84 s |
| Moderate | 2 mW | −140 dBm/Hz | −6.99 dB-Hz | 16, 32, 64 | 81.92, 163.84, 327.68 s |
| Disturbed | 2 mW | −140 dBm/Hz | −6.99 dB-Hz | 64 | 327.68 s |

The 2 mW Moderate sequence holds tone power and the scenario fixed while
increasing receiver accumulation time. A fixed-power comparison is physically
different from one that holds total transmitted energy fixed. At 2 mW
transmitted and −140 dBm/Hz input noise, the fourth, fifth and sixth
doublings from one 5.12 s copy yield 12.14, 15.15 and 18.16 dB of an
ideal energy integral before fades. Independent unknown fades can yield far
less useful weak-signal evidence than phase-stable integration. A larger
loss or greater noise reduces the nominal C/N₀ one for one, and is outside
these selected scenarios. [Unassisted soft-combining evidence](../block-reception/airtime-sensitivity.md)

Here the nominal received signal-to-noise ratio in a 160 ms matched-bin
observation is only about 0.032 (−14.95 dB). For an already known sequence
with independent Rayleigh gains, the mean shift in a sum of normalized
tone powers scales as this ratio times the square root of the number of
observations. At 64 copies that shift is about 1.45 null standard deviations
before a search over unknown words and timing offsets. This reference
illustrates why the before-fading energy integral does not by itself set
the diffuse detection threshold.

## Admission and completion measurement

Use the native Receiver evidence mode, which returns receipt and decision
telemetry without computing the GUI display planes. An ordinary two-copy
DATA record has two scheduled active words, both fixture payload 173.
Longer transmissions have one word. The receiver decides only after the
last constituent block. A successful DATA record has every active word
correct, no word admitted in the transition or quiet apertures, and
the receiver's own closure after two scored absences. A quiet search window
starts after the simulated source and delayed tail, including its 20 ms
left sample guard. An absent RF control emits zero with the same receiver
configuration and scheduled active opportunities. All receiver branches
retain the full codebook and native timing search.

The 2–32-copy cells use 15 absent-RF calibration records, 8 independent
DATA records and 8 independent absent-RF holdouts. The 64-copy cells use
7, 6 and 6 respectively to bound the local runtime. Holdout and calibration
seeds are disjoint. The seed bases are `303c497b1e85d200`,
`6bea18a352cf2780` and `c5e84322ad6fae00`. Records at the same seed
pair the choices across scenarios; those records do not supply independent
replications across modes.

For each comparison score, the cutoff is the largest statistic over all
logical opportunities in a complete scheduled absent-RF record, then over
all such calibration records. Strict exceedance yields a marginal bound of
1/16 or 1/8 per matched complete record under exchangeability with fresh
calibration. The null opportunities and radio airtime differ between rows.
The rates must not be compared as equal time exposures or used to certify
a rare false admission target. In particular, zero hits in six or eight
holdout records gives little information about a per-hour false rate.
Selected score is the native selected branch's score divided by its active
cutoff, then calibrated as one dimensionless comparison statistic.
Completion for a comparison branch uses its own above-cutoff words and
the two-absence rule. The Native policy row uses the original individual
cutoffs and the actual native-completion event, with no calibration
used to change the operating policy.

The diagnostic holds one trace per independent worker. Reported trace bytes
cover the retained trace block vector only. They exclude waveform samples,
scratch memory, schedule construction and implementation overhead. Timings
are complete offline simulation elapsed time with up to three independent
record workers. They do not measure sustained backlog or live-radio
acquisition and processing.

## Reproduce

Build the Release prototype with its normal FLTK dependencies, then run
the applicable diagnostic.

```sh
/tmp/matrix-detector-ui-build/matrix-detector-mockup --check-unassisted-link
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-unassisted-link
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-long-unassisted
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-quiet-unassisted
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-unassisted-sync
/tmp/matrix-detector-ui-build/matrix-detector-mockup --check-unassisted-arrival
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-unassisted-arrival
/tmp/matrix-detector-ui-build/matrix-detector-mockup --calibrate-unassisted-arrival
/tmp/matrix-detector-ui-build/matrix-detector-mockup --qualify-unassisted-arrival 1.0597109853285052
/tmp/matrix-detector-ui-build/matrix-detector-mockup --check-unassisted-clock
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-unassisted-clock
/tmp/matrix-detector-ui-build/matrix-detector-mockup --screen-unassisted-clock
/tmp/matrix-detector-ui-build/matrix-detector-mockup --calibrate-wide-unassisted-clock
/tmp/matrix-detector-ui-build/matrix-detector-mockup --qualify-wide-unassisted-clock 1.0597109853285052
```

The first command checks two selected cases with one record in each
calibration and holdout partition. It checks power and receiver-state
invariants rather than using one decode as a sensitivity verdict.

## Results

The Release prototype passed the two-cell smoke check in 1.01 s and the
eight-cell measurement in 59.21 s on a Ryzen 5 PRO 5650U. The full
campaign used three independent record workers. Each received trace used
the declared power, 352 positions and native soft Automatic route. The
longest traces held 128 constituent blocks and 63.7 MiB of retained
trace structs. They represented 1,310.75 s of received signal, including
the transition and quiet reference opportunities. Maximum offline
processing elapsed time for a record was 1.934 s during this
concurrent measurement. These timings describe the experiment rather
than a sustained single-stream receiver capacity check.

| Path, power, noise density | Copies | Native correct words | Native complete DATA records | Fitted covariance correct words | Fitted covariance complete records |
| --- | ---: | ---: | ---: | ---: | ---: |
| Moderate, 100 mW, −140 dBm/Hz | 2 | 16/16 | 8/8 | 16/16 | 7/8 |
| Disturbed, 100 mW, −130 dBm/Hz | 8 | 0/8 | 0/8 | 2/8 | 2/8 |
| Moderate, 10 mW, −140 dBm/Hz | 8 | 0/8 | 0/8 | 4/8 | 4/8 |
| Flat, 2 mW, −140 dBm/Hz | 32 | 8/8 | 8/8 | 2/8 | 2/8 |
| Moderate, 2 mW, −140 dBm/Hz | 16 | 0/8 | 0/8 | 0/8 | 0/8 |
| Moderate, 2 mW, −140 dBm/Hz | 32 | 0/8 | 0/8 | 0/8 | 0/8 |
| Moderate, 2 mW, −140 dBm/Hz | 64 | 0/6 | 0/6 | 1/6 | 1/6 |
| Disturbed, 2 mW, −140 dBm/Hz | 64 | 0/6 | 0/6 | 0/6 | 0/6 |

The Native policy had zero incorrect DATA words, transition hits, fully
quiet hits, and absent-RF record admissions in every row. Each row's
holdouts are small. The fitted covariance comparator had zero wrong
active words, one transition hit and one absent-RF record admission at
100 mW Moderate, one quiet hit at 2 mW Flat, and one quiet hit at 2 mW
Moderate 64 copies. The calibrated flat coherent comparator decoded
every Flat word, with seven of eight records correctly closed and one
fully quiet hit. The fixed native threshold closed all eight. Selecting
the calibrated covariance branch at the +0 dB-Hz points yielded some
real recoveries, but calibrating the ratio of the native selected score
alone gave zero words at those same points. That comparison illustrates
both a branch-selection and an admission-calibration opportunity. Lower
deployment cutoffs would need materially stronger false-alarm evidence.

Thus the unassisted 100 mW and quiet-input Moderate link succeeded in
this test at 10.24 s per word. The 2 mW flat control succeeded at
163.84 s. Phase instability and very low per-tone energy still constrain
the 2 mW diffuse link. Adding copies through 327.68 s did not yield a
native success in either tested diffuse profile, despite the 18.16 dB
before-fading total energy reference. Reducing the spectral cover or
changing how the Helper is emitted cannot explain those misses because
both optional emissions were absent.

## Longer unassisted transmissions

The word-receipt run increases the two 0 dB-Hz scenarios from 8 to 32
copies and extends Moderate, 2 mW and −140 dBm/Hz from 64 to 256 copies.
The simulator scores every constituent block, and retains only the four
logical receipts spanning the DATA, transition, and two fully quiet
opportunities. Receipt time and public ordinal are checked against the
last constituent in each opportunity. The new layout keeps the 256-copy
trace from reserving one large replay row per constituent. The received
sample buffer still spans the complete record.

The Moderate 32-copy mismatch repeats the nominal 10 mW setting with
0.15 Hz received carrier offset, a 24-sample late arrival, and a +30 ppm
receive sample clock error. The covariance template is declared at zero
delay while the physical channel has a 1 ms differential path. Results
describe this specific combined perturbation. All four scenarios retain
the configured schedule epoch, and only the mismatch row introduces
these offsets and template error.

The 32-copy cells use 15 calibration, 8 DATA, and 8 silent holdout records.
The 256-copy cell uses 7, 6, and 6. The new seed bases are
`15b0a96472ddc8a0`, `7a418eeb94c13860`, and `bc250f632d502d80`.
The nominal and mismatch 32-copy rows reuse the same trial seeds. Each
score is calibrated from whole-record maxima of its own setting before
evaluating the DATA or silent holdout. The original native policy uses
its fixed provisional cutoffs.

The Release measurement finished in 113.01 s on the same local CPU
with three independent workers. The 32-copy records score 64 constituent
blocks spanning 655.39 s including receipt support. The 256-copy records
score 512 blocks spanning 5,242.91 s. All retained four rows totaling
2.0 MiB of trace structs. One 256-copy simulation took up to 6.820 s of
offline wall time, including signal generation and receiver processing.

| Path, power, noise density | Copies | Airtime per word | Native closed | Energy closed | Covariance closed | Selected score closed |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Moderate, 2 mW, −140 dBm/Hz | 256 | 1,310.72 s | 1/6 | 1/6 | 4/6 | 3/6 |
| Moderate, 10 mW, −140 dBm/Hz | 32 | 163.84 s | 8/8 | 5/8 | 8/8 | 8/8 |
| Disturbed, 100 mW, −130 dBm/Hz | 32 | 163.84 s | 7/8 | 6/8 | 8/8 | 8/8 |
| Moderate mismatch, 10 mW, −140 dBm/Hz | 32 | 163.84 s | 2/8 | 5/8 | 0/8 | 5/8 |

The closed counts also equal correct active-word counts in these four
scenarios. Every other active word was absent except one incorrect
word from fitted energy at 2 mW. All four policies in the table had
zero transition and fully quiet hits after DATA. The only absent-RF
admission in the table was 1/8 for fitted covariance at 10 mW nominal.
The fitted flat coherent score recovered zero DATA words in all four
scenarios, with one absent-RF admission in each 32-copy scenario.

At the two 0 dB-Hz points in these trials, increasing airtime by a
factor of four moved the native policy from zero to seven or eight
closed records out of eight. Those two duration groups used independent
trial seeds. At 2 mW the 256-copy record uses about 22 minutes of air,
four times the 64-copy record, and has nominal before-fading total
`E/N₀` of +24.18 dB. The native receiver recovered one of six, and the
matched covariance score reached four of six at the fitted threshold.
This demonstrates a diffuse 2 mW recovery under a specific modeled
quiet link. Reliable communication at that power and loss still needs
improvement. Both the very long airtime and the small matched false-
admission sample limit the operational inference.

In the combined mismatch cell, fitted energy kept the same count while
fitted covariance fell from eight to zero. The native selector fell
from eight to two. Covariance-model knowledge matters even at the
stronger link, and the energy route had useful fallback evidence in
that setting. The combined perturbation leaves the separate effects of
arrival, clock, carrier, and delay error unresolved.

## Quiet mid-latitude diffuse check at 2 mW

The quiet diffuse check uses the same unassisted 150 dB link with
−140 dBm/Hz input density and −6.99 dB-Hz C/N₀. It uses two equal-mean-
power independently fading rays, 0.10 Hz full Doppler width (2σ) and
0.50 ms differential delay. These are the modeled mid-latitude quiet
conditions in ITU-R F.1487 Annex 3, §3.1. [ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I%21%21PDF-E.pdf)

The two main cells use 64 and 128 copies, occupying 327.68 and 655.36 s
of air respectively. The 128-copy control deliberately limits the
receiver covariance to the prior span of eight tones. Its waveform,
propagation, noise, full search and closure rules are the same as the
128-copy default. Every cell uses the compact word-receipt layout with
one DATA opportunity, one transition, and two wholly quiet opportunities.

The seed bases are `261a0ae78bda4100`, `85351f02cc846940`, and
`d41ef70829a36b00`, respectively for 15 calibration records, 8 DATA
records, and 8 silent holdouts. These partitions are disjoint from
earlier runs. Seeds pair the 128-copy control with the default under
identical realizations and pair the two durations at their common
trial indices. Each comparison score gets a separate cutoff from its
own calibrated whole-record maxima. The native score cutoff is fixed.

This is a bounded word-closure experiment. Its DATA exposure per cell
is 2,621.44 s or 5,242.88 s, below the 30,000 s Doppler-only lower bound
for a BER characterization at 0.10 Hz in F.1487 Annex 3, §6. Even zero
false admissions in eight silent holdouts would put the one-sided
95% binomial upper bound at about 31% per record. Field reliability,
long-run error rate, and continuous receiver acquisition require
separate measurements. [ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I%21%21PDF-E.pdf)

| Copies | Covariance lag | Native correct / closed | Native silent admissions | Fitted covariance correct / closed | Fitted covariance silent admissions |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 64 | 32 tones | 1/8 / 1/8 | 0/8 | 3/8 / 3/8 | 0/8 |
| 128 | 32 tones | 6/8 / 6/8 | 0/8 | 8/8 / 6/8 | 1/8 |
| 128 | 8 tones | 0/8 / 0/8 | 0/8 | 8/8 / 6/8 | 1/8 |

The native policy had no wrong, transition or fully quiet detections in
these trials. At 128 copies the 32-lag detector closed six paired
records missed by the 8-lag detector under the same fixed native
cutoff. With calibration, both covariance spans recovered all eight
active words, had two extra detections after DATA and admitted one
silent record. The longer span had one transition and one fully quiet
hit, while the shorter span had two fully quiet hits. The fitted
selected score closed seven versus four, with three silent holdout
admissions for each span. The fitted energy and flat coherent scores
recovered zero correct words in all three cells. The longer span's
advantage is demonstrated at the present native cutoff. An advantage
after matched false-admission calibration remains uncertain.

The Release run took 178.46 s with three independent workers. A
128-copy record contains 256 scored constituent blocks and holds
2.0 MiB in four retained rows. Maximum offline simulation time per
128-copy record was 6.882 s with 32 lags and 4.114 s with 8 lags, with
concurrent independent workloads in this run. The roughly 11-minute
word time, restricted modeled channel and small holdouts limit how
these results translate into operating reliability.

## Individual receiver-model discrepancies

The synchronization diagnosis reuses the 10 mW Moderate case at
150 dB and −140 dBm/Hz. At 0 dB-Hz, 32 copies take 163.84 s per word.
Alongside the nominal setting, four runs change one quantity each.
The received carrier can be offset by +0.15 Hz, the waveform can
arrive 24 samples (7.5 ms) late, and the receive sample clock can run
30 ppm fast. The fourth run leaves the physical channel at 1 ms
differential delay while changing the covariance template to 0 ms.

The five settings have paired trials using the first seven calibration,
eight DATA, and six silent holdout records from the seed partitions
used in the longer unassisted check above. The active trials therefore
repeat the nominal and compound controls' fading and noise draws.
The fitted thresholds for this diagnosis use the seven calibration
records per setting, for a nominal 1/8 exceedance bound per matched
comparison score and complete null record. The native policy retains
its fixed admission rule. The test measures loss under known offsets
around a configured calendar and nominal carrier.

| Change | Native closed /8 | Fitted covariance closed /8 | Fitted energy closed /8 |
| --- | ---: | ---: | ---: |
| Nominal | 8 | 8 | 5 |
| Carrier +0.15 Hz | 8 | 8 | 5 |
| Arrival +24 samples | 2 | 1 | 5 |
| Receive clock +30 ppm | 2 | 3 | 6 |
| Receiver delay template 0 ms | 7 | 8 | 5 |

Every native failure was a missed word. There were no native silent,
transition or fully quiet admissions in any setting. The fitted
covariance score admitted one of six silent holdouts in each setting
except the delay-template-only setting, which had zero. All fitted
energy rows had zero silent admissions and two wholly quiet hits
following DATA. The offline Release run finished in 35.78 s with
three independent workers.

At these offsets, static arrival and sample-clock errors each reproduced
the native decline seen with the compound perturbation. Delay-template
error alone had a smaller effect, and the chosen carrier error had no
measured effect on the native result. The +30 ppm clock accumulates
about 15.7 samples of displacement during the active word, so a single
static arrival estimate would leave some phase error in that setting.

## Held-out static arrival search

The static arrival experiment uses the same 10 mW Moderate, 150 dB,
−140 dBm/Hz and 32-copy configuration. The transmitter arrival is
set to +24.375 or −47.625 samples. These offsets lie between the
quarter-sample search points, and neither value is supplied to the
receiver. The receiver remains configured to the nominal carrier,
clock, calendar, and channel family. Both cases compare the existing
native policy and the experimental covariance search over static
arrival. For each word and aperture the experimental score combines
covariance evidence across all constituents before searching a common
arrival offset within ±64 samples. The original score, independent
energy and selected score remain available for comparison.

The three seed bases are `046af2e863b194880`, `990cbd57ed14a340`, and
`e10679fbc8b21540`. They pair the two arrivals and are disjoint from
all prior campaigns. Each arrival has 15 calibration, 8 DATA and 8
independent silent holdouts. The experimental score's cutoff is a
whole-record maximum over calibration noise, with the complete arrival
search active in both calibration and evaluation. The command first
checks receipt, search and power invariants on one record per partition
using the same seed bases shifted by 128, then measures the held-out
cases. Fitted comparisons retain the two-absence closure rule. This
experiment exercises the static arrival nuisance within the configured
aperture. General clock, drift, epoch and channel acquisition remain
to be measured.

| Static arrival | Native closed /8 | Fitted original covariance closed /8 | Fitted energy closed /8 | Fitted arrival covariance closed /8 | Maximum arrival error on correct words |
| --- | ---: | ---: | ---: | ---: | ---: |
| +24.375 samples | 2 | 1 | 7 | 7 | 0.125 samples |
| −47.625 samples | 3 | 0 | 5 | 8 | 0.375 samples |

Every correct arrival-covariance word closed successfully, with no
wrong words, transition hits or fully quiet hits. The arrival covariance,
original covariance, and native policy each admitted zero of the eight
paired silent holdouts. The fitted energy and selected score each
admitted one. Both arrival settings used the same silent noise draws,
so these counts represent eight distinct silent records per method.
The fitted arrival cutoff was 6.24931 for both. The deterministic
native scorer check and the three-record full-physics smoke passed,
with the latter taking 5.22 s. The two held-out cells finished in
67.81 s with two independent workers.

For these held-out static offsets, fitting arrival recovered much of
the covariance sensitivity lost by the uncorrected receiver. The
comparison used an independently fitted cutoff and left the current
receiver admission rule in place. The small shared silent holdout and
configured-channel scope limit conclusions about enabling the wider
search by default.

## Frozen combined arrival qualification

This qualification uses the unassisted 10 mW, 150 dB, −140 dBm/Hz,
32-copy Moderate setting at 0.5 Hz full Doppler width and 1 ms
differential delay. The operating statistic is the maximum of energy
divided by 5.65, nominal covariance divided by 6.5, and static-arrival
covariance divided by 6.25. The largest normalized score supplies the
word. The receiver declares absence if it does not exceed the frozen
multiplier. The comparison is the former admission rule, which tries
nominal covariance at 6.5, then energy at 5.65.

Calibration and qualification are separate commands. Calibration uses
63 complete silent records, all at the nominal aperture and with the
entire arrival search running. It prints the larger of one and the
largest statistic seen across the four scored opportunities in each
record. A fresh matched null record exceeds this maximum with marginal
probability at most 1/64 under exchangeability, before observing the
calibration data. Holdout counts then characterize the realized fixed
cutoff. The cutoff remains frozen throughout qualification.

Qualification uses 64 separate silent records at the same geometry,
and 12 DATA records each at nominal arrival, +18.625 samples and
−35.125 samples. The three DATA cells are paired by seed, and all
three partitions are disjoint from earlier experiments. The calibration,
DATA and silent bases are `57fa2815c94067c0`, `1f242ac9dfe37ac0`, and
`bb87ba8385c5ade0`. This is a comparison of two admission policies on
the same receipt telemetry. Each receipt's native word or absence and
each DATA closure are checked against an independently computed combined
decision. The complete-record holdout covers the scheduled opportunity,
transition, and two fully quiet opportunities.

The observed training maximum and frozen multiplier were both
`1.0597109853285052` in the Release binary with SHA-256
`71bcf795e90a26e06f3f2e5ff8eee76dabd89fdc4638b715cc92d7933b806e81`.
Calibration took 60.14 s. The same binary exercised the native
admission route with this explicit cutoff on all holdouts. Parity with
the independent receipt and closure computation passed.

| Holdout | Nominal admission | Combined native admission |
| --- | ---: | ---: |
| Silent records admitted | 1/64 | 0/64 |
| Nominal arrival DATA closed | 12/12 | 12/12 |
| +18.625-sample arrival DATA closed | 1/12 | 11/12 |
| −35.125-sample arrival DATA closed | 2/12 | 12/12 |

All admitted DATA words in both policies were correct and closed.
Neither policy had a transition or fully quiet hit after DATA. The
DATA batches took 11.72, 12.08 and 13.00 s with four independent
workers, and the silent holdouts took 61.17 s. Zero of 64 puts the
one-sided exact 95% binomial upper bound at about 4.57% per complete
matched silent record. This bounds the realized cutoff in this
geometry. Acquisition of arbitrary calendar epochs, longer messages,
varying clock or channel parameters, and long-term field rates remain open.

## Targeted receive-clock hypotheses

The receive-clock experiment uses the same unassisted 10 mW Moderate
link and 32-copy word. Its covariance branch evaluates three candidate
rates, −30, 0 and +30 ppm. DATA tests pair two perturbations by seed.
The on-grid setting uses +30 ppm with zero static arrival. The
off-grid setting combines −29.4 ppm with +12.875 samples of static
arrival displacement. The nominal policy and fitted static-arrival
search supply comparisons on the same records.

The common silent records use zero true rate and arrival offset. The
receiver scores all four opportunities with all three rates.
Fifteen records fit each cutoff from whole-record maxima. Eight
disjoint records test silence once, and eight paired DATA trials cover
each perturbation. The calibration, DATA and silent seeds start at
`711a34f52e11cd00`, `596a7d12c7d4d7c0`, and `d351a399ac17bb60`.
A separate disjoint timing pair exercises the same +30 ppm waveform and
noise twice. Its static and three-rate runs are sequential. Static
covariance words and scores, native decisions, and completion events
must agree between the two operations. The timing compares whole
offline simulations. The nine covariance histogram banks hold about
49.4 MiB of coefficients, in addition to other receiver buffers.

The paired timing check preserved the original static score, native
decision, and closure in all four opportunities. Static-only simulation
took 1.841 s. The three-rate operation took 4.401 s on the same noise
and fading realization, an additional 2.560 s. Coefficient storage
was 51,830,784 bytes for the nine banks. Those timings and storage
costs describe this native diagnostic and its configured search.

| Receive clock and arrival | Nominal native closed /8 | Fitted static-arrival correct /8 | Fitted static-arrival closed /8 | Fitted three-rate correct /8 | Fitted three-rate closed /8 |
| --- | ---: | ---: | ---: | ---: | ---: |
| +30 ppm, zero arrival offset | 0 | 4 | 3 | 8 | 6 |
| −29.4 ppm, +12.875 samples | 0 | 5 | 3 | 8 | 6 |

The three-rate score produced no wrong active words or silent
admissions on the eight shared blank records. Each DATA cell had
one transition and one fully quiet admission, so six of eight
records closed cleanly. The fitted static-arrival branch admitted
two of eight shared silence records. The original fixed admission
admitted zero. The three-rate calibration cutoff was 6.02872. On
all correctly scored DATA, the chosen rates were +30 and −30 ppm
respectively, with maximum errors of 0.0 and 0.6 ppm.

The deterministic native clock check and the sequential timing pair
passed. The four independent batches took 49.46 s for training,
24.99 s for silent holdouts, and 24.29 s and 22.67 s for the two DATA
settings while other validation was running. The rate hypotheses
restore useful sensitivity at these offsets. The sparse grid, small
silent holdout, and extra detections after DATA leave general rate
acquisition and default qualification open.

## Wider receive-clock grid

The wider-clock experiment uses the same 10 mW, 150 dB, −140 dBm/Hz,
32-copy Moderate link. The detector declares 17 sample-rate hypotheses
from −32 to +32 ppm in 4 ppm steps, independent of simulated truth. At
these settings the nearest grid point is at most 2 ppm away, equivalent
to up to 1.05 samples of change across the configured DATA word, or
0.524 samples at either edge when timing is referenced to the midpoint.
The ±64-sample arrival search is also referenced to that midpoint. A
32 ppm rate moves the midpoint about 8.39 samples relative to the
initial offset. Joint support is defined by the midpoint arrival and
rate pair. These bounds describe the model geometry. The holdouts
measure whether the detector can still close the word at selected
offsets.

The resource screen runs one complete record with +15 ppm clock and
+12.875 samples of static arrival, using seed `09d35ba17a62b8c0`.
It reports resource cost and the clock score from each public receipt
while the qualified static policy still controls admission. The full
experiment adds the best clock-search score divided by 6.75 to the
existing normalized maximum over energy, nominal covariance and static
arrival. A fresh 31-record nominal silence calibration takes the maximum
across all methods and all opportunities. The multiplier is the larger
of this maximum and the frozen static multiplier `1.0597109853285052`.
The separate holdout command uses that unchanged multiplier. The
calibration rank gives a marginal matched-record null exceedance bound
of 1/32 under exchangeability before observing the training records.

There are 32 fresh silent holdouts with all 17 rates evaluated, then
eight paired DATA records at each of four conditions.

| Clock | Arrival | Condition |
| ---: | ---: | --- |
| 0 ppm | 0 samples | Nominal |
| +15 ppm | +12.875 samples | Inside the former 30 ppm gap |
| +14 ppm | −18.625 samples | Positive grid midpoint |
| −30 ppm | +7.375 samples | Negative grid midpoint |

The calibration, DATA and silent seeds start at `333c59b7de8297c0`,
`864fd2908c3115e0` and `efa0b815c96d5700`. All are separate from the
resource screen and previous experiments. The frozen static policy
is reconstructed on the same receipts. The harness checks each native
wide-clock admission against the independent normalized branch maximum
and compares message closure. All routes retain all words and the same
four complete receiver opportunities. The timing measures offline
simulation on independent records. A live continuous receiver needs
additional service and hardware qualification.

The isolated resource screen processed the 655.36 s of public receive
opportunities in 22.231 s. The replay timeline reaches its last detector
receipt at 656.01 s. Its four logical receipts fit in 2.0 MiB of retained
trace structs. The 51 frequency-difference coefficient banks held
293,707,776 bytes (280.10 MiB). Peak native process RSS was 319,052
KiB (311.57 MiB), measured by the Linux child-process resource counter
for the single screen executable. The search chose 16 ppm and the
correct DATA word with raw score 9.876744 at true +15 ppm. The frozen
static policy declared that DATA opportunity absent.

The 31-record training maximum was `1.0325049700860869`. The static
floor therefore set the frozen multiplier to `1.0597109853285052`
before qualification. Training took 489.76 s with four independent
workers, with up to 72.254 s per complete record during the concurrent
run. The isolated screen and concurrent batch expose different
hardware load. Calibration and qualification used the same Release
executable with SHA-256
`0568b59178b8342d16937fd435a395fa2683fc80b149047c6028f6d7daa3ac7f`.

Both the frozen static policy and the wide native policy admitted
0/32 fresh silent records. The silent batch took 482.86 s with four
workers, with up to 60.846 s per complete record under that load.
Zero of 32 yields a one-sided exact 95% binomial upper bound of
8.9% per matched silent record for either policy. These counts leave
rare false admissions insufficiently characterized.

| DATA setting | Frozen static closed /8 | Wide native closed /8 | Batch elapsed time |
| --- | ---: | ---: | ---: |
| Nominal | 7 | 7 | 120.96 s |
| +15 ppm, +12.875 samples | 4 | 8 | 121.33 s |
| +14 ppm, −18.625 samples | 3 | 6 | 121.19 s |
| −30 ppm, +7.375 samples | 3 | 7 | 121.43 s |

Every correct DATA decision closed in these cells. Neither policy
admitted a wrong word or detected a word in the transition or fully
quiet windows. The native combined decisions and DATA closure matched
the independent calculation. The +15 ppm result closes the tested gap
of the previous coarse-rate diagnostic. The two midpoint draws also
benefit from the wider grid, with some active words still absent.
Together the four DATA batches and silent holdouts used approximately
968 s with four independent workers. The largest per-record time across
calibration and holdouts was 72.254 s for the four-word receive record.
This validates the named fixture cases. A continuous receiver with an
unknown calendar, wider clock error, clock changes during a word, or
other propagation settings requires additional evidence.

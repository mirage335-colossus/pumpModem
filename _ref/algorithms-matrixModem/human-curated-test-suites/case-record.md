# From an operator's question to a regression check

[Working manuscript](README.md) · [Methods and data](methods.md) · [Source inventory](sources.csv)

This record preserves decisions from the main Matrix Modem development
conversation that are difficult to recover from commit subjects alone.
Short quotations are user wording, with chat line wrapping removed.
Explanations and headings are editorial. A quotation establishes what was
asked. A Git reference identifies a change that can be inspected. Neither
establishes who wrote each line or what would have happened without AI.

The sequence below follows the questions rather than assigning inferred
timestamps to chat messages. The repository history used for the suite
runs from `c58a59a5` on 11 December to `f85eca35` on 17 December 2026.
The discussion of the prototype and operating constraints began earlier.
Use the [frozen revision instructions](methods.md#checking-the-software-record)
when a linked file has changed.

## Decisions preserved from the conversation

| Episode | Operator intervention | Inspectable response or evidence | What it changed about evaluation |
|---|---|---|---|
| 1. A runnable suite | “Please include an option to run all of these spreads” near the highest accepted path loss. The user next separated GPSDO and ordinary radios. | `c58a59a5`, `78f17ce2`. HF expanded to four configurations and the loss search went from 190 to 210 dB. A02–A10 include five 52-row logs. | A case the planner rejects or makes easier needs a visible explanation. The planned operating point belongs beside the verdict. |
| 2. Cost on the user's machine | “only one test seems to run at a time, the others remaining queued.” A worker also reportedly disappeared after several minutes. Later requests distinguished retained data from the DSP workspace. | [Batch scheduling](../../../src/gui/matrix/test_suite_batch.hpp), [admission](../../../src/gui/matrix/test_suite_admission.hpp), [workspace](../../../docs/matrix-modem.md#dsp-workspace). A04–A10 show progressively richer accounting. | Record completion time, overlapping jobs, memory, and actual stage work. A report of a disconnected worker alone cannot establish a cause. |
| 3. Oscillator motion | “The drift may be bounded by a certain maximum rate” and the direction can change under heating, cooling or a power cycle. The user challenged a whole-word daily sinusoid. | `a9e6b166`, `373ba156`. [Geometry counterexample](../fsk-long-duration.md#daily-motion-search-and-spectral-loss) and [environment assumptions](../../../docs/matrix-modem.md#carrier-slew-without-a-prescribed-shape). | A strong result under a convenient motion law was conditional. A smooth 30-hour example could need about 74 times the allowed residual in a particular 116.51-hour geometry. This calculation tests coverage. It cannot estimate a failure rate. |
| 4. Power interruption | “one random interruption up to 1/3” was subsequently clarified as “proportional to the decibels margin for transmitter energy loss”. | `8d0685d8`, `d005fcdc`, `4982482a`. Compare A11–A20 with A21–A22. [Budget audit](methods.md#figure-2-and-the-outage-audit). | Testing a third of nominal energy and a third of surplus energy stresses different requirements. Preserve the time, position, phase reset and frequency on return. |
| 5. Persistent misses | “Intuitively, it would seem that if the margins exist, failures should not occur.” Two OCXO Moderate logs and a later Round 35 Best report provided counterexamples. | A21, A22, inline report I1 below. `befe360e`, `4982482a`. [Sub9 experiment notes](../../../docs/matrix-modem.md#sub9-waveform-and-carrier). | Check the placement of surviving energy. Preserve a gap in seconds even when visits become shorter. Test absence of false openings alongside restored delivery. |
| 6. Two different uses of repetition | The operator asked for a one-pass check on local hardware and separately for a checkbox that “should only log failures (not successes)” and continue until cancelled. | `f5b6f5a7`. [Failure history](../../../src/gui/matrix/test_suite_failures.hpp). A30 and A32 are extracts of failed rounds. | Repetition is useful for finding cases to investigate. A failure-only extract lacks successful trials and may have lost older entries. |
| 7. Radio realism | “the IC-7100 oscillator model would be used” at microwave frequencies. Outside EME the user specified at most 44.1 kHz available audio sampling and questioned retaining an unusable UHF case. | `082f9e8b`, `11421d64`, `5f9d83b2`, `5c1e13cb`. [Tuning and capture](../../../docs/matrix-modem.md#eme-converter-and-receiver-tuning). | Equipment names can designate a stability class. Wide intermediate frequency (IF), tuning, acquisition time and sample bandwidth must be logged. UHF dropped its CB-class button. |
| 8. Reference lock | The user asked to assume “a current verified lock” at both ends before communicating with a capable GPS-disciplined oscillator (GPSDO). | A23–A29, `f7b45b39`. [Matched planner comparison](../../../docs/matrix-modem.md#comparing-the-earlier-hf-suites-with-auto). | Distinguish a changed oscillator assumption from a code gain. Holdover or loss of lock needs its own evidence. |
| 9. The negative case | Noise openings “as often as every few 10bit intervals” were reported as distracting. The operator asked for both no transmission and a wrong-key transmission with no spread. | `0cf5a397`, `44b421b6`. A31–A33. [Coherent openings](../../../docs/matrix-modem.md#coherent-openings-under-strong-unrelated-transmissions). | Define success as silence through sufficient searched exposure. The anecdotal frequency and the desired roughly daily target are neither measured rates nor release criteria. |
| 10. Exposure and cost | The original greater of 60 hours or 3,000 words became the greater of “20minutes of simulated baseband time or just 5 10bit intervals”. The user also excluded these tests from the ordinary aggregate. | The [guide](../../../docs/matrix-modem.md#test-suites) and `plan_false_admission_suite` document the independent menu. A32 distinguishes exposure shortfalls from actual false DATA. | Shortening the routine check trades exposure for practicality. Repetition remains available. A compute cap cannot turn insufficient evidence into a pass. |
| 11. Unwanted and wanted stations together | “Please test and quantify the ability of Matrix Modem to receive the intended transmission” with a competing station. Office communications and tracing equipment noise motivated the request. | `7ae6c50f`, `3d66ec0f`. [Keyed overlap comparison](../../../_appraisal/algorithms-matrixModem/keyed-overlap/README.md). | Rejecting every signal would ace a silence-only check. The positive counterpart requires exact wanted DATA and closure under overlap. The later FEC channel terminology avoids implying orthogonality. |
| 12. Time, filtering and hopping | “Clock sync does not imply anything about the presence or absence of GPS DO.” The operator also asked for a rounded SSB filter as the routine stress condition. | `f8804f3c`, `d98c240a`, `3d9ae3ba`, `ecb2827e`. [Current controls](../../../src/gui/matrix/screen.cpp). | Timing knowledge, frequency stability, hopping, receiver filtering and pilot power are distinct variables. Preserve the pre-filter configuration when replaying a historical result. |
| 13. Maintaining the tests | The user wanted stable draft buttons, hidden developer tabs and the FHSS tab visible only for a list. | `563073e8..f85eca35`. [Shared tests](../../../tests/test_gui_matrix.cpp), [native adapter](../../../tests/test_fltk_adapter.cpp), [browser runtime](../../../tests/test_wasm_runtime.mjs). | Tests themselves had embedded an obsolete assumption that Test Suites was always visible. Exercise the transition into and out of Developer mode and verify that the first list can actually be entered. |

## The executable design

### Base cases at the pinned revision

The [suite planner](../../../src/gui/matrix/test_suite_plan.hpp) defines the
17 configurations and the sets of applicable spreads. The historical
all-band exports A23, A26 and A28 each show 130 **base rows**. This arithmetic
is useful for explaining their shape. It is not the number of successful
executions promised by today's multi-run button.

| Family | Configurations | Spread coverage | Base rows | Selected link assumptions |
|---|---|---|---:|---|
| HF | IC-7100, GPSDO, Mediocre, Free-Running Crystal | 13 each | 52 | 30 MHz shift, 1 mW, −174 dBm/Hz, 3 dB reserve, loss ceiling 210 dB |
| Sub9 | GPSDO TCXO, GPSDO OCXO | None, Sub9 Best, Sub9 Moderate | 6 | 8,125 Hz carrier, zero shift, 50 mW, 109 dB, −89 dBm/Hz, 3 dB reserve |
| Earth–Moon–Earth | GPSDO OCXO, GPSDO hobbyist XO, IC-7100 Wide IF, Mediocre Lead-in, IC-7100 Lead-in | EME Focused | 5 | 5.8 GHz shift, 1.5 kW, 186 dB, −178 dBm/Hz, 3 dB reserve |
| Acoustic | Independent crystal declarations | None, Acoustic Worst | 2 | 1 W, 4.21 dB, −73.5 dBm/Hz. The sensitivity suite requests 96 dB reserve and adds 96 dB attenuation. |
| VHF | Mediocre, IC-7100, GPSDO | 13 each | 39 | 144 MHz shift, 40 W, −174 dBm/Hz, 3 dB reserve, loss ceiling 250 dB |
| UHF | IC-7100, GPSDO | 13 each | 26 | 450 MHz shift, otherwise the VHF link budget |

The 13 include None, Acoustic Worst, three Sub9 declarations, five HF
declarations, two Aurora declarations and EME Focused. A spread label is
a delay/Doppler model. A row called “Sub9 best” in the UHF section uses
a UHF radio. The actual Sub9 link uses a directional combined electric
and magnetic receive antenna as its scenario rationale. These are modeled
equivalent budgets, without field calibration here. Historical CB-class and
IC-class labels correspond to the later Mediocre and IC-7100 settings.
The scripts preserve the labels actually printed.

### Which conditions run together

- **Ordinary runs 1–3.** Select skip, no overlap, +3, −3, −10 or −20 dB.
  Defaults are −20, −3 and no overlap. Positive means the unwanted station
  is stronger at the receiver before fading and muting. The +10 and +20 dB
  comparisons are development probes outside that menu. No overlap still
  includes the channel, fresh noise and scheduled interruption.
- **Runs 4–7.** Simulated frequency-hopping spread spectrum (FHSS) uses a
  separate loss model. The default illustration uses Fake FCC at 0.4, 20,
  40 and 0.4 seconds per dwell with 30% obstruction. Affected dwells lose
  the signal or gain 90 dB of background noise. Run 7 defaults to Helper
  Carrier +13 dB. Independent draws prevent a paired estimate of pilot
  benefit from a simple Run 4 versus Run 7 comparison. The planner quotes
  the link again. Infeasible conditions may be skipped.
- **Receive filter.** The default is IC-7100 Soft, 2.4 kHz, for radio
  cases including radio negative controls. Acoustic and actual Sub9 bypass
  it. The modeled wider filter extrapolates from the 2.4 kHz measurements.
  See the calibration and limitations in the [suite guide](../../../docs/matrix-modem.md#test-suites).
- **Separate menus.** Clock stress uses HF Mediocre, 10 ms clock error,
  10 ms propagation region, 0 ms offset and 70 ms audio error per station.
  False Admissions uses two conditions per configuration, with spread None.
  Neither is part of ordinary **All Test Suites**. Negative tests ignore
  the overlap selectors. Acoustic negative tests use 60 dB reserve and
  nominal receive level. HF and VHF/UHF start at 154 and 200 dB loss,
  respectively, reducing loss when necessary.
- **Runtime constraints.** Native cases can run concurrently within CPU
  and DSP memory budgets. Browser-only execution is cooperative. An
  assignment is a batch. Its size, endpoint and elapsed time matter.
  Test to Fail holds the selection until cancelled, with a 256 KiB rolling
  failure log. Status includes skipped and omitted work.

### Oracle, exposure and randomness

[`simulate_suite_case`](../../../src/gui/matrix/test_suite.hpp) checks
the event sequence against scheduled UTC addresses and payloads. The
ordinary payload `0101010101` is decimal 341. An extra word, unexpected
completion or unexplained input gap defeats a pass. The ordinary case
requires one physically scored quiet slot. For automatic tuning, the
receiver must confirm tuning, open during the lead-in, receive the payload
and meet the expected completion and planned-gap conditions. Counting every
missed lead-in word as a lost payload would misstate the late-entry contract.

The negative test requires no DATA or completion and sufficient **searched**
time, at least max(1,200 s, five DATA intervals). Setup and receiver fill
are distinct from exposure. The wrong-key case must actually exercise an
in-band transmission. After 15 minutes of compute and at least two monitored
intervals the program can stop at a processing boundary. The limit excludes
queue time. Incomplete coverage, exhaustion or unexplained gaps cannot
establish successful rejection. Background impulses are synthetic and can
be absent, sparse or frequent. [Exposure accounting](../../../src/matrix/simulation.cpp)

The conversation requested fresh temporary cryptographic randomness.
[Case seed generation](../../../src/crypto.cpp) uses a temporary AES-256
key. [Batch preparation](../../../src/gui/matrix/test_suite_batch.hpp)
assigns case seeds before scheduling. The outage and RF-return generators
use distinct seeded `mt19937_64` streams. A propagation seed and scheduled
opening help reconstruct modeled conditions given the same build and
settings. Background noise is renewed. Both the negative test's unrelated
transmitter and the regular overlapping station use temporary keys. The
separate developer control `wrong_key_control` substitutes a fixed key for
the sender. See `OverlapSource` and `wrong_key_fixture` in the
[simulator](../../../src/matrix/simulation.cpp). A repeated seed cannot
establish identical samples, an identical temporary key or equal contention.

## Failure records that can still be located

The first two records were pasted inline. They are outside `cases.csv`.
They preserve essential fields from the user reports that the manuscript
would otherwise lose.

**I1 · Round 35, Sub9 GPSDO OCXO, Best.** Planned 109.0 dB, 0.0025 Hz
rate, 0.005 Hz spacing, two cells per visit, 3.6 hours displayed, 11.13 dB
modeled margin, 3 dB requested. UTC opening `1797163235328000000` Unix ns,
propagation seed `16610820567570022579`. The zero-based outage `15:9:0`
removed visits 16–24 of 32 for one hour, 180 J or 28.12% of nominal energy.
Phase reset, no RF shift. Penalty 1.43 dB, 9.70 dB left, 30.76% allowed.
DATA 0/1, missing or unexpected closure, peak energy score 8.574.
The line did not quote its cutoff. This is the **Best** fixture below,
distinct from the Moderate examples.

**I2 · Round 2, UHF IC-class, Sub9 Best spread.** Planned 201.4 dB, 98.3 s
DATA, 15.625 Hz spacing, 48 cells per tone, 3.08 dB modeled margin,
3 dB requested. UTC opening `1797236492288000000` Unix ns, propagation
seed `4444706721680747152`. The outage `11:2:0.603456807368079` lasted
6.144 s, with 6.25% energy lost, 0.28 dB penalty, 2.80 dB left, phase
reset and +271.555563 Hz return offset. DATA 0/1. Peak score 4.037 against
9.260. The log reports 203.208 s capture and 17.291 s receiver service,
11.75× real time at peak concurrency of 30. Fast processing and successful
reception are separate outcomes. The project's description of the 201.4 dB
miss is a scenario match. The separate successful UHF control at seed
`16000171924217470505` must not be substituted for I2.

**Table 4. Links from reports to native regression fixtures.** A match uses
the supplied time and seed, with the stated geometry conversion. Opening
values are Unix nanoseconds. For EME the listed opening is the captured
suffix, distinct from the start of the entire lead-in.

| Source and line | Opening | Propagation seed | Preserved condition |
|---|---:|---:|---|
| A11 L18 | 1797159718912000000 | 1032796772453691389 | TCXO Moderate, first muted visit 7, count 8 |
| A12 L18 | 1797159827456000000 | 3198160463997451508 | TCXO Moderate, first 11, count 9 |
| A12 L34 | 1797159827456000000 | 3488688028249586976 | OCXO Moderate, first 4, count 9 |
| A21 L35 | 1797161498624000000 | 16120286856694336728 | OCXO Moderate, first 7, count 8 becomes first 14, count 16 with half-length visits |
| A22 L35 | 1797161566208000000 | 5859753262753348958 | OCXO Moderate, first 1, count 7 becomes first 2, count 14 |
| I1 | 1797163235328000000 | 16610820567570022579 | OCXO Best, first 15, count 9, with negative controls |
| A23 L626 | 1797225951232000000 | 12392118959969779172 | EME CB-class missed first sweep, second sweep given additional lead-in |
| A30 L2 | 1797237159936000000 | 9697306124153257753 | EME CB-class, outages obscured ascending sweeps, reversed sweep exercised |

The six Sub9 entries map to `sub9_moderate_interrupted_acquisition` and
`sub9_best_interrupted_acquisition` in
[the simulation tests](../../../tests/test_matrix_simulation.cpp).
The two EME entries map to `matrix_eme_suite_acquires_after_a_missed_sweep`
in [the GUI tests](../../../tests/test_gui_matrix.cpp). These EME controls
explicitly turn off the later SSB filter to retain the earlier channel.
The [tuning record](../../../docs/matrix-modem.md#test-suites) describes the
ten-word suffix that ended too soon and the 14-word suffix that allowed the
second sweep to acquire. A30 also contains other failures. No assertion
is made that every submitted failure has a corresponding regression.

## How to read a failed stress test

The separate clock-sync button illustrates why preserving an unsuccessful
run matters. The [native development check](../../../docs/matrix-modem.md#test-suites)
covered 13 HF Mediocre plans at the three ordinary overlap settings. It
passed 38 of 39. Sub9 Moderate at −20 dB overlap failed on the HF link
(seed `834110`, requested Unix start `1800000000` s). The natural concern
was that narrower timing search had excluded the signal.

The follow-up compared both search policies on **the same new samples**
and timestamps. Both missed with peak score 13.073. In the HF Typical
control (seed `834119`), both recovered the DATA and quiet. Guidance
reduced CPU energy evaluations from 1,543,785 to 231,954 in that capture.
The comparison weakens one explanation of the miss. It cannot reproduce
the original noise and unwanted key, establish equivalent sensitivity or
convert a drop in one work counter into an end-to-end speedup. The
original failed run remains in the record.

## What the critiques added

**Even a green report could prompt a useful question.** A01, A03, A05,
A07 and A09 questioned abrupt changes in sensitivity, airtime, device
routing and workspace despite successful HF rows. A04 reported 1,273.7 s
wall time. The [stage accounting](../../../docs/matrix-modem.md#review-of-the-12737-second-hf-suite)
found that the GPUs rendered 70.99% of the samples but received only 1.68%
of the receive assignments. A CPU proof can remove candidates before a
GPU scorer needs them. Neither counter measures Tensor Core utilization.
A matched four-core check of four warmed 8.192 s Crystal HF Typical quiet
windows reduced median wall time from 94.5 to 52.5 ms at the same scored
sample and hypothesis counts. This is evidence about those windows only.

**Explanations were revised.** A24 interpreted several lower quoted
losses as potential performance regressions. A25, titled *Updated RF
Benchmark Assessment Following Codex Investigation*, explicitly changed
that interpretation. It separated oscillator uncertainty from receiver
capability and pointed out why more memory alone could not make a
whole-word prediction cover arbitrary changes in frequency. This is
evidence of how a supplied critique responded to the investigation.
It gives no independent measurement of the assistant's contribution.

A27 observed a clean run but questioned the costs. The operator then
specified a precondition for a locked link. Both ends would establish
lock before transmission. The environment headers of A23 and A26 say
“Auto (Indoor operation)”. A28 says “Auto (verified GPSDO lock, indoor
operation otherwise)”. A29 highlighted stronger GPSDO quotes. Table 3
of the [manuscript](README.md) checks the quote changes directly.
The five HF suite wall times in submission order were 2,041.5, 1,273.7,
530.4, 432.1 and 441.4 seconds. The compatible GPU counts, worker budgets,
software and timing instrumentation varied. A speedup ratio from this
sequence would lack a matched baseline.

**Tests were also revised.** The final UI task asked that advanced pages
require Developer mode and the list editor require a list selection.
Requiring an already valid list to expose its editor would have prevented
first use. The implementation exposes the editor immediately, preserves
the accepted receive schedule and blocks transmission until a valid list
is applied or the mode changes. During the prior development turn the
assistant reported fixing outdated Developer-mode assumptions and stale web
control identifiers. The shared Matrix test exceeded a 15-second internal
suite wait under concurrent build load and passed when rerun alone without
a deadline change. This observation does not identify the timeout's cause.
A separate Fast Modem web fixture expected an older label and numeric preset.
It failed before Matrix selection. Neither event is a radio trial or part of
the counts in Table 1.

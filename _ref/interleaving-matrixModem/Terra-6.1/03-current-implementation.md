# Current Matrix Modem: what is and is not protected

Research audit, 26 December 2026. The inspected repository revision is
`5df7a7769134c72ddafe8c078f989a33f804abba`; the working tree was clean at the
start of this audit. Matrix source, headers, tests and CMake are unchanged
between that revision and `9896a34f`, the source revision of the earlier
[Fable investigation](../Fable-5.2/10-the-requirement-and-the-present-structure.md).
This is a read-only source and evidence assessment, not a new execution of
receiver tests or a claim of a newly qualified waveform. Source links identify
the implementation inspected; line numbers refer to this revision.

## Findings at a glance

* The phrase “10-bit interval” is meaningful here as a **logical DATA word**:
  ten payload bits are jointly encoded in a waveform sequence whose duration is
  profile-dependent. It is not necessarily a single FSK tone or a fixed unit of
  time. Repeated fading within that sequence can erase or degrade multiple
  tone observations.
* Fixed-frequency coded MFSK can stripe already coded tone placements of up
  to seven adjacent words, subject to lower profile-dependent limits. It is
  not generally whole-message protection. Frequency-hopping coded MFSK and
  non-coded-MFSK profiles use cross-word depth one in this mechanism. Certain
  other profiles spread visits **within** a word, a different operation.
* Each word's codebook and decision concern that word. No outer erasure code
  in the inspected path reconstructs an absent word from other DATA words.
  Consequently a wholly lost group is unrecoverable by later intact groups;
  the limitation holds even with an otherwise noise-free receiver and cannot
  be repaired merely by adding signal power to the intact groups.
* The RS-44 recordings expose material unequal coverage, missing starts,
  premature completion, and acquisition problems. Both flown cases used the
  older contiguous ordering. The later seven-lane layout was **not** tested on
  air in either record. A simulation fitted to one pass suggests a benefit for
  striping but cannot establish its general sensitivity or probability of
  successful message reception.
* Mathematical energy accounting for a layout is useful, but an equal
  share of nominal received energy is not a decoder guarantee: the specific
  surviving code labels, noisy wrong-tone scores, search, clock and frequency
  uncertainty, framing, and completion all matter. A separately coded
  message-wide design still needs its own verified end-to-end evidence.

## 1. From message to on-air observations

The [message codec](../../../src/matrix/message.cpp#L25) packs a stream of bits
MSB-first into ten-bit words. Text is compressed and padded before packing;
raw bits are also packed into words ([message.cpp](../../../src/matrix/message.cpp#L167)).
The 1,024 possible values of a logical word form the candidate set, not 1,024
new payload bits. Word count and message kind have local bounds. The message
codec's serial packing is not itself message-wide error or erasure correction.

For each word, the [modem schedule](../../../src/matrix/modem.cpp#L802)
constructs keyed masked linear label relationships and tone positions for the
candidate words. The standard explanation and its profile qualifications are
in the [FSK specification](../../../_appraisal/matrixModem-FSK.md#L77): 32
labels, each generated from the same input word, are repeated `L` times, for
`32L` placements in coded MFSK. In compact profiles the number of label bits
depends on the available positions, and a shuffled position map sends distinct
label values to distinct positions. Different ten-bit DATA candidates can
nevertheless share a label and thus a tone position at a particular visit
([label construction](../../../src/matrix/modem.cpp#L822),
[position mapping](../../../src/matrix/modem.cpp#L952)). The
receiver uses the collection of noisy placements to distinguish the whole
candidate, not a separate hard decision on every input bit. Repeated copies of
a label do not create independent new input information. Labels and physical
positions vary with the particular waveform and keyed schedule, and a code's
ability to distinguish competing words after losses depends on **which**
labels survive.

For coded MFSK, the word's label placements are shuffled across the 32`L`
slots ([modem.cpp](../../../src/matrix/modem.cpp#L880)); this supplies
within-word time distribution, not recovery of a wholly absent word. Other
long-hold and hopping paths have different visit/round arrangements. An
isolated word's duration therefore depends on the selected symbol and profile:
for example, the [26 December RS-44 record](../../satellite/Astra-6.3/measurements/rs44-matrix-20261226/README.md#L40)
used 96 placements of 1.28 seconds, three copies, and 40 short looks per
placement, totaling 122.88 seconds per word. The [24 December record](../../satellite/Astra-6.3/measurements/rs44-matrix-20261224/README.md#L73)
used 1,280 placements of 16 milliseconds, 20.48 seconds per word. A fade
inside one 1.28-second placement may affect some or all of its 40 looks; the
actual effect depends on the detector and timing, not simply the placement count.

## 2. How far present cross-word striping reaches

The [depth calculation and placement map](../../../include/datapump/matrix/modem.hpp#L303)
apply cross-word interleaving only when `coded_mfsk` is enabled and RF hopping
is disabled. The maximum depth is seven, further restricted by the number of
copies, search visits, and available time-history budget. A long or expensive
profile may have depth one. These limits reflect the declared receiver search
geometry, and are not mathematical limits on all possible receivers.

The transmitter partitions a sequence into groups no wider than that depth;
the last incomplete pair is balanced where possible. For depth seven,
16 DATA words form groups of `7 + 4 + 5`; eight form `4 + 4`. For depth two,
an odd number leaves a singleton. See [group construction](../../../include/datapump/matrix/modem.hpp#L327).
If any slot in a computed group is explicit physical quiet, the sender does not
transpose through that group ([tone_observation.hpp](../../../src/matrix/tone_observation.hpp#L95)).
An acquisition train, if configured, can consequently affect grouping; it is
not an outer message code.

Inside a striped group, a stripe has one placement from every lane. Public,
deterministic lane rotation varies the lane's position; distinct permutations
of each 32-visit round also help avoid a mistaken blind-search alignment
([modem.hpp](../../../include/datapump/matrix/modem.hpp#L341)). The schedule
cache takes each word's already chosen tone and inserts it into the group
([tone_observation.hpp](../../../src/matrix/tone_observation.hpp#L160)). The
mapping rearranges existing transmissions, preserving their number and
independent per-word identity. It adds neither redundant words nor a cross-word
recovery equation. The public stripe rotation is a useful periodic-gate
mitigation, not proof against every periodic timing, every scattered erasure,
or an adversarial loss pattern.

For an explicit counterexample, take the valid `7 + 4 + 5` grouping at depth
seven and erase the entire middle group. This removes one quarter of the
message's equally long DATA duration and all tone observations for its four
words. The other 12 words carry no code equations for those four. Two messages
which differ only in those words produce the same surviving waveform outside
that group, so those survivors cannot distinguish them. If all other time is
noiseless, a global energy loss of only `−10 log10(12/16) = 1.25 dB` still
cannot establish all 16 words. The construction assumes equal nominal DATA
word durations, loss of that entire group, no correlated information supplied
elsewhere, and ignores quiet/preamble energy; it is a structural counterexample,
not a measured message-error rate or an assertion that natural fades select
that pattern routinely. Similarly, because one lane owns one tone per stripe,
selectively erasing that lane's placements removes its word while potentially
leaving most of the group. A channel need not know the schedule to produce
harmful concentration: periodic fades and layout periods can interact, though
specific collision probabilities require a specified channel model.

More encouragingly, for a single contiguous blackout within one group,
striping tends to share the lost placements across its lanes. The independent
[geometry test](../../../tests/matrix_interleave_survival.hpp#L13) counts whole
intact tones after an arbitrary sample-aligned single blackout in one
particular 1,280-tone word profile. For example, with a 20-second blackout it
expects at least 29 intact tones at depth one, 966 at depth four, and 1,100 at
depth seven. These are **counts**, not probabilities of decoding: the test
charges even a one-sample touch against an entire tone and does not simulate
SNR, acquisition, completion, or all loss patterns. It is not evidence that
seven-word striping works across an arbitrarily long message.

The previous [Fable derivation](../Fable-5.2/10-the-requirement-and-the-present-structure.md#51-one-contiguous-loss-derived)
models 96-tone words and reports, for 16 words in groups `7 + 4 + 5`, a worst
single-loss share around 12% at a nominal 3 dB per-word energy-retention
threshold. That is a layout/counting model, not a measured error probability.
Its gate comparisons show that certain periodic short-fade cases can penalize
a few-tone striped layout relative to a contiguous word; their results are
specific to the tested patterns and do not show a general disadvantage of
interleaving. The earlier random-rotation bound was not established for the
implemented public cyclic-hash rotation. The useful research conclusion is
that long blackouts and shorter recurring fades must both be tested, not that a
single pattern ranks every layout.

## 3. Planner, search, decoder and physical completion

The planner assesses modeled link budget and explicit interruption cases;
periodic-relay handling sweeps phase for applicable candidate layouts
([link_plan.cpp](../../../src/matrix/link_plan.cpp#L2046),
[periodic check](../../../src/matrix/link_plan.cpp#L2304)). It compares the
modeled word margin with requested reserve and bounds work and workspace. Its
candidate preference includes interleaving within an airtime tolerance
([link_plan.cpp](../../../src/matrix/link_plan.cpp#L2344)). These provisions
are valuable engineering approximations; they do not establish that the
operator's selected dB reserve protects the same fraction of an entire message
against every placement and shape of loss. Nor does an estimated per-word
margin furnish extra parity for a lost word.

Receiver cost grows with hypotheses and span. For coded MFSK the current
profile exposes a sum of clock trials across all candidate widths through the
maximum ([modem.hpp](../../../include/datapump/matrix/modem.hpp#L392)), while
its history aperture scales with group depth. This is an explicit architectural
tradeoff, not a proof that current limits are the highest feasible complete
receiver ceiling. Wider or globally coded proposals must measure complete
acquisition, data processing, buffering, latency, and ordered completion, not
just a permutation or inner decode kernel.

The [coded MFSK scorer](../../../src/matrix/coded_mfsk.hpp#L592) forms
candidate-word scores from spectral observations and makes a hard word choice;
it does not expose a general message-wide soft erasure decoder. Its `erased_`
state serves particular high-energy/interference handling paths
([coded_mfsk.hpp](../../../src/matrix/coded_mfsk.hpp#L239),
[retention condition](../../../src/matrix/coded_mfsk.hpp#L439)); its existence
must not be mistaken for an outer-code erasure guarantee. The current choice
can use noisy individual observations within a word, but once a word is
emitted as a hard decision that is different from carrying a calibrated list
or posterior into a message-wide decoder.

The receiver can represent an uncertain missing lane in some interleaved
groups; singleton misses can be classified as physical quiet, and the
configured series of quiet observations can complete a message
([receiver.cpp](../../../src/matrix/receiver.cpp#L5663)). GUI message history
handles gaps and uncertainty as incomplete where they are known
([message_history.hpp](../../../src/gui/matrix/message_history.hpp#L171)); it
does not recreate the missing payload. The absence of an already-detected
prefix cannot always be inferred from a valid-looking suffix. Transport EOF,
synthetic zeros, an audio-device discontinuity, a continuous RF fade, and
actually observed quiet are different situations: an explicit input
discontinuity resets acquisition and uncommitted support
([receiver.cpp](../../../src/matrix/receiver.cpp#L6000)); an RF fade need not
be signaled as such. The recorded [24 December transmission](../../satellite/Astra-6.3/measurements/rs44-matrix-20261224/README.md#L73)
scheduled one quiet slot, whereas the [26 December transmission](../../satellite/Astra-6.3/measurements/rs44-matrix-20261226/README.md#L49)
required five. A future design must account for late joining,
reacquisition and lost ending as well as the data code's distance.

Tests exercise implementation-level features including ordered lanes and
selected lost-group cases ([test_matrix_interleave.cpp](../../../tests/test_matrix_interleave.cpp#L264),
[lost-group scenario](../../../tests/test_matrix_interleave.cpp#L352)). Those
are finite configured fixtures; a test that reacquires later DATA after a
lost group does not reconstruct that group or prove whole-message reception.
Specifically, the test defines the `7 + 4 + 5` arrangement, mutes its entire
middle group, and expects those four slots to be reported as quiet while the
later five words are received. This source assertion illustrates the exact
structural gap above; it is not a newly observed execution.

The [long-interleaving test](../../../tests/matrix_long_interleave.hpp#L5)
also defines noisy cases with four and seven RS-44 words in one group: a
blackout of 1.05 word durations, three fixed severe attenuation intervals,
specified Gaussian-noise seeds, bounded carrier and clock search, and five
quiet opportunities. It asserts ordered payload recovery. Its acquisition
window and UTC address are constrained by the test; it does not establish
arbitrary starts, loss shapes, or messages crossing groups. This source
exists, even though the earlier Fable text stated that no corresponding noisy
long-erasure result existed. The test's existence is not proof of execution or
success during this audit.
No tests or new benchmarks were run as part of this documentation audit.

## 4. What the satellite recordings do and do not demonstrate

| Evidence | Observed result | Appropriate limit |
|---|---|---|
| [RS-44, 24 December](../../satellite/Astra-6.3/measurements/rs44-matrix-20261224/README.md#L73) | Seven contiguous 20.48 s words; the New Mexico replay recovered three, treated a faded word as completion and rendered `AB`; a later separate restart recovered word 6. No complete original-audio recovery was reported. | Known-tone relative excess varied markedly; especially weak word ratios are uncertain. Audio was not calibrated RF IQ. The record cannot identify rotation, polarization, antenna, drive or other mechanisms as the sole cause. |
| [Fitted comparison](../../satellite/Astra-6.3/measurements/rs44-matrix-20261224/README.md#L117) | On a synthetic signal with one record-fitted envelope and two noise seeds, seven-way striping recovered the message in both trials and the contiguous baseline did not. | This is an informative simulation under its stated fitted geometry and receiver settings, not an on-air striped trial or a probability estimate. |
| [RS-44, 26 December](../../satellite/Astra-6.3/measurements/rs44-matrix-20261226/README.md#L40) | Four 122.88 s words, each 96 placements, depth one. NM recovered four offline after frequency correction, attenuation, and accounting for the missing lead-in. It changed band before all quiet observations; a two-site offline replay completed. NY recovered words 2–4, then rendered plausible but wrong `bdpi` for `ab3pi`. | No one receiver provided both all four words and all quiet observations. The stock frequency search failed. Late start, front-end/receiver processing and tuning affect interpretation alongside unequal signal strength. This was not a prospective independent blind qualification. |
| [Later fade analysis of that record](../Fable-5.2/measurements/rs44-20261226-fade-record/README.md) | Observed power and detection changed over long portions; a roughly minute-scale dip appeared at two sites. | Shared timing does not prove a common uplink cause. Averaging, detection floor, receiver passband and automatic gain limits mean these data cannot supply a general fading distribution or determine sub-second behavior. |

The 24 December synthetic comparison is especially useful as a motivation to
examine message-span diversity. It does not establish that the current layout
would have decoded the original transmission. The 26 December actual field
build reported depth one, whereas the present source could choose a wider
layout for this profile and word count. A result from one is not evidence of
the other. Neither recording alone proves every failure was caused by
insufficient interleaving; quiet completion and frequency acquisition remain
separate observed problems.

## 5. Concrete questions for the next research and validation steps

1. Define public waveform and message protection scope: all supported DATA
   word counts, waveform types, realistic prefixes/suffixes and intermittent
   observed windows. State code and acquisition assumptions separately.
2. For every proposed layout and code, search loss patterns including a
   single whole group, all placements of one lane, start/end truncation,
   multiple bursts, slowly varying attenuation and phase-slipping periodic
   gates. Establish identifiability for the surviving labels before claiming
   noisy decoding performance.
3. Measure the complete receiver with calibrated noisy survivors, confidence
   and false-admission accounting, no assumed message or recovered opening,
   real reacquisition and actual scored quiet completion. Check that a lost
   start or interior interval is surfaced rather than silently rendered as a
   complete message.
4. Compare candidates at matched transmitted energy, airtime, bandwidth,
   permissible latency, error target, memory and full search work. Include
   different waveform profiles and long messages beyond seven words, not just
   the two historical satellite geometries. An unmeasured coding or layout
   option is a research candidate, not a demonstrated implementation.

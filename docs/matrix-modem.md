# Matrix Modem

Matrix Modem is available in the Data Pump modem selector. The native
implementation in `src/matrix/` and `include/datapump/matrix/` provides the
experimental ten-bit HF profile. The shared GUI, live audio and headless
simulation use those same waveform and receiver paths.

## Operation

Selecting Matrix Modem opens **Console** in native Live receive mode. Listening
starts automatically when the audio device is available and resumes after
transmission. Console shows captured I/Q and its FFT before detector scoring,
with 160 ms rows. It retains
512 rows and displays the newest 128 rows during live follow, about 82 seconds
of history and 20.48 seconds in the live viewport. Frequency is translated by
the configured tune offset. Captured rows and scored receiver decisions are
identified separately.
The waterfall uses dim blue for lower levels and white for the top of the
active plane's scale. Thin amber brackets sit outside the detected tone's
frequency bin so its intensity remains visible.

The compact link declarations at the top of Console apply automatically.
**Link command** exports the accepted declarations as a launch command.
Paste a Matrix link command and choose **Load** to validate and restore its
declarations together. Its options describe the link budget and oscillator
and spread settings. Advanced waveform overrides and message drafts are
configured separately.
The Console action follows **Operation**. It shows **Transmit message** for
Live audio and **Run simulation** for Simulation. Switching into Simulation
clears the plots and their cursors. Completed entries stay in the received
message browser until a new simulation runs or you clear the history.
The Console **Security** and **Encryption key entry** controls select the
public Amateur key or a named entry from a keyfile. Use **Open keyfile…**
or **Generate keyfile…** to manage the file through the shared key service.
The transmit editors sit above the received-message browser,
followed by the I/Q scope and detector waterfall. The waterfall sits beside
the selected receiver decision and per-tone phase plot. Select a received message
to inspect its exact bits and seek to the latest observed DATA tone in the message.
The plots resume live follow after three seconds without inspection gestures.
If the plot history has expired, the message details show that the samples are
unavailable.
The editor label ending in `→` marks the draft selected for
transmission. Editing text shows its encoded words in Transmit bits. Editing
the bits selects Raw. **Use text** or **Use bits** restores the other saved
draft when available.
Text uses the fixed prefix table with a default limit of 64 bytes. It packs
the compressed bits directly into ten-bit DATA words and fills any unused
bits of the last word with ones. The receiver consumes whole prefix codes
before discarding that final padding, which preserves trailing spaces.
For example, `t` compresses to `010` and sends the single word `0101111111`.
The Console estimates DATA airtime separately from the following quiet time.
Raw mode accepts 1 to 890 bits and pads an incomplete last word with zeros.
The receive browser retains the complete words in both modes and labels a
valid text interpretation as **Possible text**. Arbitrary raw words can also
have a valid interpretation. Compact framing removes the old CRC-16 and
marker. Both text peers need the same framing version.

Choose one or two scored quiet slots on Console. One is the default, and both
peers must use the same count. A possible text interpretation is previewed after its
first scored quiet slot when the selected count is two. **Delete message** and
**Clear received** are in the browser header. Both hide a removed incoming
entry through its scored closure while reception continues. Use the
scrollbar, wheel on any plot, **Previous row** or **Next row** to inspect
history. Moving through scored events updates the plots, receiver decisions
and selected message together. **Ctrl+wheel** on the scope, waterfall or phase
plot zooms all three in time around the current observation. Scroll out to
return to the normal scale. **Follow**, the scrollbar's down arrow, or three
seconds without inspection resumes live follow at normal scale. An active
scrollbar drag keeps the selected time in view while capture and scoring continue.
At normal scale the scope spans one configured word plus 20%. Captured I/Q
fills that window as samples arrive and uses bounded min/max summaries for
longer profiles. The compact **Scope view** selector is at the top of the right
sidebar, beside the plots. Visualization controls sit below the plots. The
bottom row shows replay controls, live status, estimated link margin and
CPU/GPU activity. **TX Volume** at the far right adjusts playback gain for the
next live transmission. The default **100%** preserves the original sound-card
output level. This setting leaves the system mixer, received audio, simulated
levels and link-planner power unchanged. Higher values can clip ordinary output.
The embedded counts report Matrix projection and scoring assignments over
the last ten seconds, including the Vulkan and CUDA stages. The traces show Data Pump's process CPU utilization
relative to available CPU capacity and the monitored GPU's device-wide
utilization. Matrix matches the scoring adapter to driver telemetry using
its device UUID or unique PCI address. Missing samples leave gaps. The display shows **N/A** when
the visible interval has no usable telemetry.
**Auto** uses decoded tones when a measured tone is
in the displayed time window and shows captured I/Q while waiting for tones.
During transmission, the scope shows decoded tones
from the generated signal for the submitted draft. The TX waterfall shows
that signal over the displayed Matrix frequency grid. TX observations use
source time before device buffering. At the end of transmission, both plots
return to receive follow and the previous receive scope view. Select
**Transmit output** to inspect the retained TX tones or the simulated signal
before the channel.

Select **Decoded tones** under **Scope view** to inspect a word after the
receiver accepts it. The trace uses the fitted timing and carrier to mix each
measured tone to twice the waveform profile's nominal frequency spacing.
This gives two cycles in one reciprocal-spacing interval and four in a tone
held for two such intervals. The current 6.25 Hz spacing gives a 12.5 Hz
scope frequency, with two cycles in 160 ms. The blue reference uses the keyed
phase of the decoded candidate. When the observations agree, the display applies one
common receive phase correction per word. With insufficient agreement, the
keyed sine remains visible and the caption flags unverified alignment. A
receive phase offset can then contribute to the excursions.
When the measured trace follows the reference closely, the two read as one
thin blue line. Where the traces separate, the fill shifts from amber beside
the reference to red farther away. The measured red outline stays substantially
brighter than the fill. The fill and tone bracket brighten with the median
magnitude of the filtered complex samples. Fill contrast above the background
follows the square of the relative tone amplitude. Received tones are compared
with the strongest typical level in the same scored word through the cursor,
including tones outside the zoomed view. Transmit brightness uses the output
sample scale. Bright red spikes mark brief high-crest samples within the
observed tone intervals. Each bracket marks an observed flat tone interval.
When the brackets are too narrow
to resolve the cycles, the overview shows a neutral amplitude envelope and
the detail trace shows the newest visible tone. Zooming preserves the sample
times and phase of both traces.
On TX, the observer uses the submitted waveform's known tone schedule and
measures the generated samples in each full flat interval.
The native observer filters and downsamples the mixed waveform, targeting
about 16 retained points per scope cycle. The per-tone storage bound can
reduce that density on long holds. Each recorded tone retains its timebase,
and the scope uses the physical time of each filtered point. Short impulse
markers retain their sample offsets separately from the filtered trace.
The number in each bracket is measured coherence as a percentage. It compares
coherently combined power with the mean power of independent in-tone
projections to measure phase consistency.
The caption shows the latest tone within the selected scope window when
the brackets are too narrow for text.

Use **Console** to declare the link and see its application state.
**Matrix Setup** contains the detailed estimate, manual geometry,
audio device, calendar and compute policy. GPU is enabled by default.
**Default (fastest)** compares the eligible CPU and accelerator strategies as
work repeats. **CPU only** or turning GPU off uses host processing. **GPU only**
requires Vulkan for coarse energy scoring. CPU preparation, confirmation and
stages without a device implementation can still run on the host.
Matrix Processing identifies the executed routes and any fallback.
Agree on epoch, starting ordinal, nominal shift, copies and tone hold at both
ends. Reuse a key and address only for the same test fixture. Use a fresh
ordinal for a new live transmission. The built-in Amateur key is public. Each
admitted ten-bit word is an inert numeric value.

### Configure from the link budget

Enter DATA transmit power in W, mW or dBm, net path loss, input-referred
receiver noise density and the extra margin to budget. The default −174 dBm/Hz
is an ideal thermal reference near 290 K. Enter a higher noise density for
receiver noise figure and site noise as appropriate. Spread, baseband oscillator
and shift oscillator use the same declarations as Fast. RF shift is the
physical translation frequency used to calculate oscillator error. The smaller
nominal audio shift still addresses and places the keyed Matrix tones. The
oscillator presets supply relative static ppm figures, and the spread preset
supplies Doppler width and path delay. Constant radial motion shifts the
carrier. A deterministic rate of change requires separate information about
motion or the oscillator, so routine link setup uses no linear drift trial.
Matrix Simulation retains independent actual drift and receiver drift trials
for stress tests. [ITU-R HF channel model](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I%21%21PDF-E.pdf#page=4)

The plan computes received dBm by subtracting loss from transmitted dBm. It
subtracts the noise density from received dBm to obtain C/N₀ in dB-Hz. Word
energy over noise density adds `10 log10(word seconds)` to C/N₀. The displayed
seconds and transmitter joules per bit divide the DATA duration and energy by
ten. Message completion adds the configured number of full quiet slots.

The provisional noncoherent model starts at 26 dB block E/N₀ for 64 flat
cells, near the existing scoped flat off-grid checks. An independent energy
sum's noise standard deviation scales with the square root of its cell count,
so the target changes by `5 log10(cells/64)`. A bandwidth allowance models
increased noise in the occupied Doppler width and a timing allowance accounts
for the fraction of a 160 ms tone overlapping the declared excess delay. A
rectangular-cell projection estimate accounts for residual drift between the
available signed trials when a separate drift bound is supplied through the
native planning API.
The displayed margin is available energy minus this provisional target. It
is a planning estimate for the configured HF waveform. Receiver admission,
channel fades and search trials still need statistical qualification.

The planner chooses the shortest usable one-cell profile from 1 through 64
copies in powers of two, preserving the declared position pool. It sets
carrier search from oscillator error, clock trials at zero and their signed
endpoints, and the spread energy aperture from the declared Doppler width.
For native planning with three drift trials, the largest
centered residual is a quarter of the drift bound times the word duration.
The automatic model admits durations with a residual of at most half the
tone spacing. A link that
exceeds the available energy or receiver search limits is reported as outside
the plan. A fitting declaration commits to transmit and live receive and
populates the simulation's block E/N₀, spread and search setup. Console shows
**Applying…** briefly after an edit, including when it has already taken effect.
Text edits settle briefly before application, and active transmissions and
simulations finish with the configuration they started with. Rejected edits leave the
last accepted link active. Accepted plans set default simulated carrier and clock offsets within the
declared oscillator bounds and preserves explicitly edited test impairments.
An injected carrier outside the receiver search is reported with both its
offset and the search radius. Once scoring finishes, Console reports the
number of intended words recovered and whether the expected quiet slot
closed the message. Paced replay continues independently.
A manual geometry change resumes manual settings. Set matching waveform
geometry at both peers. The declared
power sets the drive when radio calibration is enabled. The radio or its
operator controls physical output power otherwise.

The unshifted grid has 352 positions from 450 through 2,643.75 Hz, 6.25 Hz
apart. A cell lasts 160 ms. The profile sends one keyed, constant-amplitude
tone at a time with one phase assignment throughout each held tone. Label
copies change the number of tone slots and hold changes their duration. With
two copies and single-cell tones the DATA block lasts 10.24 s. Hold supports
1 through 32 cells. Standard live output renders audio in chunks, so longer
durations do not require a full PCM tape in memory. The optional
0.4 s hopping schedule uses two one-cell tones per hop and takes 12.8 s for the
same word. Each hop has 20 ms quiet and 20 ms of raised-cosine ramp at each
edge. The guarded HF pool uses 128 positions from 1,475 to 2,268.75 Hz before
nominal shift. It uses a separately addressed codebook with two labels per
position and needs at least two independently mapped copies with hopping off.
Each endpoint uses the selected one or two fully scored quiet blocks for
completion. Capture interruptions break a pending quiet count and EOF leaves
an incomplete episode open. After closure, the blind receiver searches for a
fresh DATA start beginning with the next unused ordinal.

In **Matrix Simulation**, set the modeled channel and receiver settings.
A run uses the active Console message or bits. With an empty draft, it uses
the **Simulation words** field. The TX preview renders the first DATA word
from the same source. Each new simulation draws fresh Gaussian
background noise from an OS-seeded cryptographic generator. The propagation
seed repeats the fading parameters. Replay uses the original simulation's
captured observations. The receiver runs an independent DATA search without
the simulated transmitter's actual arrival or address. Optional, independently keyed cover
adds shaped Gaussian IQ across the selected position pool and its skirts
before the composite enters the channel. Its linear power setting is
referenced to unit mean-square DATA IQ. The cover stops with the last DATA
block and the receiver searches the resulting signal directly. The operation
row reports estimated transmit airtime, supplied playback progress, and a
simulation compute estimate once measured input progress is available.
Replay defaults to fitting the full episode into **3 s**. It reveals measured
post-channel I/Q and FFT rows along a shared sample timeline. Receiver decisions
appear at their scored sample times. Long episodes sample the display rows
across the episode and retain exact diagnostics for scored receipts. **Cancel**
stops computation or replay, and **Replay** starts the retained episode again.
**Clear received** discards received messages, plots, replay and queued DSP
work. Active live capture reopens with a fresh receiver on the same calendar.
Changing the detector plane, track, phase reference or selected history row
leaves detection unchanged.
**Matrix Processing** shows executed assignment counts, stage wall times,
input and scored frontiers, and the input backlog. It shows the actual routes
for projection, coarse coherent scoring and fine search, including device work
and fallback. CPU and GPU assignment times may overlap. A device activity
sample and a completed receiver assignment measure different things.

The **Raw acquisition aperture** diagnostic is on Matrix Processing. It may
show one bounded below-cutoff candidate from live acquisition. It is not added
to the received-word history and cannot indicate DATA or message completion.
A completed simulation with no public receiver receipts can retain its final
raw candidate for inspection.

The separate emitted-composite preview shows the expected TX spectrum with the
configured DATA noise reference and source time. It uses the native waveform,
including the selected cover and Helper, before the propagation channel.

The guarded profile supports an experimental Helper pair and canonical
Auxiliary waveform. Helper lead and tail are independent of DATA timing.
The optional receiver aid measures the common carrier from observed IQ and
can add a coherent frequency trial after independent DATA search misses.
DATA establishes the start, address and message completion. A passing
independent DATA decision retains priority. Pilot phase is used only to
estimate the carrier.

In **Matrix Transmission**, calibrated live TX accepts independent FSK and
cover powers and a full-scale radio PEP reference in W, mW or dBm. With live
Helper enabled, the guarded, unshifted profile also checks modeled leakage
into the protected DATA band. The PEP estimate includes the generated
composite and its 48 kHz envelope reconstruction. The report describes the
modeled drive at **100% TX Volume**. A different TX Volume scales the delivered
amplitude. The transmitter checks the requested waveform and the adjusted drive
against the calibrated PEP limit before playback. Physical filters, emission
masks and radio gain require separate measurements.

## Experimental address and receiver

Keys use the existing independent AES and Serpent roots. Each context starts
with the ASCII string `datapump/matrix-fsk/address/v1`, a zero separator, a
purpose string and a second zero separator. The guarded profile appends
`/hf128-experimental-v1` to the purpose before the second separator. The fields are epoch and ordinal
as separate unsigned 64-bit big-endian values, nominal shift divided by 10 as
a signed value encoded modulo 2³², and an unsigned 32-bit item index. The last
two fields are also big-endian. Distinct contexts derive the whitening, label
matrix, mask, slot order, placement, phase and hop streams. Purpose strings
use the prefix `datapump/matrix-fsk/` and suffix `/v1` for `payload-whitening`,
`matrices`, `symbol-masks`, `symbol-order`, `placement`, `phase` and
`hop-shift`. The item is the zero-based tone for placement and phase, the
zero-based hop for hop-shift, and zero for the other streams.

The mask uses the low ten bits of two little-endian bytes from the
AES-256-CTR and Serpent-256-CTR confidentiality cascade at byte offset zero.
The payload is XORed with that mask. Schedule random numbers use the AES
DATA stream at byte offset zero in each child. A 32-bit draw reads four
consecutive bytes in big-endian order. For a bound `N`, reject values below
`(2^32 − N) mod N` before taking the result modulo `N`. The same draw rule
drives backwards Fisher–Yates permutations.

Each of the 32 label matrices draws eight low-ten-bit rows. The guarded
profile resamples a row until it adds an independent equation. The XOR of
the row parity and the corresponding mask bit sets each label bit. Nonhopped
order shuffles the complete repeated symbol sequence. Hopped order shuffles
each copy independently and adds a separately drawn shift in −6 through +6
bins to its two marks. Draw the per-tone placement map in increasing
position order before shuffling. Its pool covers all 352 positions for
ordinary HF, indices 6 through 345 for hopping, or indices 164 through 291
for guarded HF. The byte label selects a position modulo the pool size.
The low two bits of the first per-tone phase byte give the keyed quarter-turn.
The six [native and Wasm vectors](../tests/test_matrix_wire_vectors.cpp)
cover each geometry with positive and negative nominal shifts and fixed keys,
epochs, ordinals and words. They check the word mask, selected tone positions,
symbols and phases, and fingerprint the complete keyed schedule and geometry.
The appraisal waveform uses research schedules with a different address.

The receiver evaluates all 1,024 candidate words for each admitted timing,
ordinal and carrier hypothesis. The initial lattice uses 20 ms timing steps
and 3.125 Hz carrier steps. Data-supported refinement adjusts the next
calendar prediction using a fixed lookahead. Per-tone energy and a dyadic
coherent-window ladder score independently. The energy branch includes a
three-bin spread alternative and has priority when it passes. It requires both
energy support above the noise reference and contrast against all 1,024 word
scores in the same hypothesis. The contrast check rejects the reproduced
unrelated-key signal that otherwise crossed the absolute energy cutoff through
leakage. Per-row noise normalization is reused only for identical sample apertures. Coherent sums
remove the keyed phase and the trial carrier progression. Hopped coherent
windows stay inside one hop. Long coherent windows on the coarse lattice
can lose weak signals even when a finer coherent search can recover them.

The optional simulation and command-line **Fine phase acquire** searches
integer sample apertures, sub-sample signed phase slopes, and residual carrier
at half a cycle across the block or finer. It covers every word in the local
start and carrier bank. It requires
one-cell tones and an explicit blind start window. It uses the nearest FFT
bin across the configured carrier radius and bounds retained score tiles.
The sub-sample phase correction leaves the integer window edges in place.
At half-bin residual, the reused single-cell bin projection can
lose up to about 0.92 dB from rectangular-aperture mismatch.

Optional clock and drift settings test zero and the two declared signed
values for each dimension. The clock trial resamples observed IQ with the
shared bandlimited interpolator. The drift trial removes a quadratic phase
term. These settings are discrete hypotheses. A declared diffuse covariance
adds an independent bounded eight-lag score for two equal-power Gaussian
rays. The covariance branch's per-mark cap and full-codebook contrast guard
reject the reproduced unrelated-key input in the uncapped covariance model.
An optional wider triangular energy aperture runs alongside single-bin and
coherent scoring. These branches use provisional cutoffs for the selected
search geometry.

### Native search strategies and dispatch

The receiver starts with CPU work and learns from bounded timing history for
comparable work shapes. Timings include host preparation and finishing work,
transfers and device completion. Coarse energy and coherent scoring can split
disjoint hypotheses between the CPU and Vulkan. On the same projection tile,
the receiver compares CPU energy with Vulkan coherent, Vulkan energy with
CPU coherent, and sequential Vulkan scoring where both stages are supported.
The second overlap direction also covers hopping. Eligible fine-phase batches
can split disjoint trials between the CPU and CUDA. A processor that takes
longer alone can still finish a useful shard while the other processor works.
The scheduler compares the completion time of the whole ready assignment.
It refreshes the sequential scoring comparison periodically under backlog so
initial CPU or device setup timings cannot lock in an old placement. A broad
ready coarse search can start Vulkan setup alongside schedule generation and
projection. When a measured fully device-based assignment is keeping up under
backlog, Automatic can defer a complementary route whose CPU step alone takes
more than twice as long. It revisits that route when caught up.

Vulkan scoring can open up to four physical adapters with distinct UUIDs.
The initial candidate order favors discrete adapters and then local memory
capacity. For each recurring shape, Matrix times solo routes and progressively
wider combinations ranked by measured service. It refreshes the ranking after
another round of solo measurements. Timings include staging and output merge.
Repeat assignments shift work toward the earlier finishers.
A failed scoring shard is retried on a surviving adapter, followed by CPU
fallback in Automatic if required. Results are consumed in public hypothesis
order. `--vulkan-adapters N` limits the native simulator's Vulkan pools to one
through four adapters per stage. Per-UUID receipts attribute completed work,
while the Console utilization indicator follows one active device.

Cold Vulkan and CUDA FFT setup wait until recurring CPU projection has spent
0.35 s or 0.10 s respectively and at least 128 apertures are ready. The
setup budget accrues during backlog as well as ordinary reception. These
are scheduling heuristics based on the observed startup costs. Forced device
routes initialize immediately. A measured split can run disjoint CPU and
GPU FFT rows within one staging-fit assignment. Vulkan compares solo adapters
and splits of whole VkFFT row batches across physical adapters, within the
current coordinator and workspace budgets. It takes more measurements before
opening another adapter for a shape that can use only one queue. A split
preserves the number of padded device batches. The measured cost covers the
ready CPU rows, accelerator staging and the join before scoring. Separate
receipts record the combined assignment and each device's portion. Automatic
can rebuild a failed projection from the original input.
Solo measurements can refresh a previously winning split when the receiver
catches up. On CPU held tones, a bounded worker-local ring can reuse
normalized apertures among starts spaced one cell apart. The scheduler
measures reuse against projecting each row independently. Aggregate ring
workspace is capped at 8 MiB.

Calendar tracking and receipt commit stay ordered on the host. Idle CPU lanes
can project already received apertures for later work during a Vulkan
coherent assignment. During sustained CPU scoring, Automatic can measure
whether a Vulkan FFT prepares those apertures in parallel. The planner covers
acquisition and aligned windows, including held cells and hopping when a
compatible processor assignment is available. It caches at most 128 raw FFT
rows by absolute input sample coordinate, before normalization. Future work
uses the received prefix and the current acquisition bound. It joins before
input or calendar state changes. An input gap retires the cache. The live
audio queue may coalesce already queued contiguous
packets up to one 16,384-sample push chunk, while preserving a discontinuity at
the front of the next chunk. Default software worker capacity remains twice
the effective logical CPU count.

Coarse search can submit two adjacent ready groups together. In configured
timing each group uses its own public ordinal. In blind acquisition the
groups share the stable address menu. If the first acquires DATA, the
receiver discards the second group's search result and follows the acquired
calendar. The receiver commits in chronological order and waits for both
groups to pass the bounded DFT certificate before using approximate quiet
results. A second group runs ahead only when its samples are already
present. `--serial-groups` compares service against the single-group route.
Helper, affine, covariance and fine-phase search continue to prepare and
score one group at a time. CUDA FFT and matrix DFT retain one device per
receiver. Device contention and ordering are still managed at stage and
group boundaries.

| Stage | Native strategies | Scope |
| --- | --- | --- |
| Aperture projection | CPU FFT, CPU sliding recurrence, batched Vulkan FFT, CUDA cuFFT, disjoint CPU and device FFT, compensated and bounded CUDA matrix DFT | Sliding reseeds from a full FFT on each eligible one-sample fine-phase tile. Exact held-cell projections on the same grid can share normalized CPU FFTs. Automatic keeps affine interpolation and FFTs together on the CPU where device staging slowed service. The compensated FP16 route remains explicit. The bounded INT8 route can compare against exact routes for eligible warm one-cell groups. It accepts certified negative results and replays other results using the reference FFT and complete scoring pipeline. See the [conditioning and decision bounds](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#conditioning-a-tensor-core-projection). |
| Coarse energy | CPU FP32 gather with AVX2 and scalar routes, Vulkan FP32 gather, or a disjoint split | Vulkan shares strided projection rows and keyed maps across hypotheses. Position and quarter-turn phase are packed into one resident map bank, reused only while its map-bank identity and spans match. Each hypothesis returns a 20-byte maximum, moments and candidate summary. The host resolves candidates in the original FP32 addition and tie order. |
| Coarse coherent search | CPU and Vulkan direct sums, disjoint splits and complementary energy/coherent assignments | Nonhopping schedules of up to 2,048 tones use dyadic sums. With two tones per hop each scorer sums coherent pairs, then adds power across hops, including any final singleton at its actual exposure. Energy and coherent Vulkan scoring share packed position-and-phase maps. Large ordinal menus are split into banks of complete schedules that share the projection grid. |
| Fine-phase coherent search | CPU direct and shared keyed gathers, optional CUDA FP16 operands with FP32 matrix accumulation | CUDA batches compatible residuals within the same timing, ordinal and nearest FFT bin. Pair-only GEMM forms adjacent-tone sums, then a bounded device epilogue reconstructs the dyadic windows, including the final partial exposure. It requires a nonhopping schedule of up to 128 tones and at least eight residual trials per arrival. The CUDA pool can split complete arrival groups across devices when a batch has enough groups. CPU scoring covers other trials, including short residual groups. |

The affine clock interpolator keeps a double-precision resampled bank capped at
16 MiB for matching source and calendar geometry. Opposite drift trials can
reuse those samples while applying their distinct phase progression. Coherent
acceleration retains all 1,024 word scores within a trial and the dyadic window
normalization. A CUDA build with a CUDA C++ compiler builds the stacked FP16
matrices on the device and reduces the FP32 products to normalized maxima
before readback. Near the coherent admission cutoff and above it, the CPU
checks the trial with the reference scorer. Automatic comparisons check
agreement before preferring a device route. The first successful batch on
each CUDA adapter also receives a CPU comparison. These guards do not establish
rare-event false-admission or near-threshold recovery rates; matched capture
trials across the supported profiles are still required.

Live audio uses the automatic projection, energy and coarse coherent routes.
Fine-phase search retains its explicit one-cell and bounded arrival-window
configuration. The Console's ordinary live link plan uses coarse acquisition.
Fine search changes the number and spacing of searched timing hypotheses, so
deployment there requires its own sensitivity and backlog measurements.

Automatic mode completes a failed device assignment through the CPU and
reports the fallback. A required accelerator failure is reported instead.
The configured calendar, word space, physical quiet observations and ordered
completion rules apply to every route. The thread budget and device workspace
limits also apply during exploration.

The late-start regression covers broadband score saturation, capture
partitioning and a later sample gap. The simulator uses a bounded
bandlimited fractional-delay kernel. At a half-sample delay, linear
interpolation would have lost approximately 6.5 dB at the grid edge,
confounding any weak-link comparison. A two-ray diffuse simulation uses two
independent gain processes scaled to preserve mean link power. These
corrections apply to the simulation and do not establish physical channel
representativeness.

## Evidence and limits

Joint timing and carrier error can harm step-phase FSK, even when each
offset alone looks benign. Recent work on noncoherent Doppler-uncertain FSK
also supports soft evidence, under a space-channel model without diffuse HF
fading. The prototype's implications for fine timing, phase-sensitive
combining and severe spread remain relevant to this profile.
[Hinedi, Simon and Raphaeli](https://doi.org/10.1109/26.380125) ·
[Gómez-Vilardebó et al.](https://doi.org/10.1109/JSAC.2024.3365881) ·
[Matrix timing coverage](../_ref/algorithms-matrixModem/fsk-timing-coverage.md) ·
[Soft combining](../_ref/algorithms-matrixModem/fsk-soft-combining.md)

The high-fidelity Robust studies separate carrier-phase motion, group delay
and disappearance of propagation modes. The Alaska HF beacon data report
Doppler and group delay at one-minute cadence, so they motivate testing
nonstationary paths while leaving subsecond Matrix phase behavior unresolved.
In particular, two extinguished active words and two transmitted quiet slots
can be observationally indistinguishable. An outage trial must evaluate
truncation and reacquisition, including when a real path resumes.
[Aricoche et al.](https://doi.org/10.3389/fspas.2026.1848834) ·
[High-fidelity skywave research](../_ref/highFidelity-triple_Robust_Modem/Astra-6/30-skywave-1-to-30mhz.md) ·
[Bounded phase refinement](../_appraisal/highFidelity-triple_Robust_Modem/hf-phase-refinement.md)

The nominal input power from 2 mW through 180 dB of net path loss is
`2 × 10⁻²¹ W`. With ideal 290 K thermal noise alone, approximately 317 s
of DATA exposure is needed to accumulate 22 dB block E/N₀. This is an
energy accounting example at the chosen E/N₀. Each additional 10 dB in
input-referred noise or net path loss multiplies the time by ten. Actual
decoding also depends on timing, fading, spread and missed coverage.
[Weak-link calculations](../_ref/algorithms-matrixModem/fsk-weak-link-sensitivity.md) ·
[ITU-R P.372-18 radio noise](https://www.itu.int/rec/R-REC-P.372-18-202609-I/en)

A bounded flat-channel comparison at 11 dB-Hz fixed received C/N₀ used two
seeded captures per duration with fractional arrival, 1.45 Hz offset and the
same local acquisition bounds. It recovered and closed 1/2 one-copy words
and 2/2 words at each of two and four copies. For a diffuse 22 dB block E/N₀
case with hidden ordinal and fractional timing, it closed 1/2 at 0.5 Hz and
0/2 at 20 Hz. Widening the declared energy aperture from ±1 to ±3 bins
recovered neither of the same scoped 20 Hz cases. At fixed 11.897 dB-Hz and
±3 bins, two, four and eight copies closed 0/2, 1/2 and 2/2 respectively
in those 20 Hz fixtures. A flat off-grid comparison
with 173 ppm and 0.087 Hz/s injected, against 0 and ±300 ppm and 0 and
±0.2 Hz/s trials, closed both 26 dB words. The broad and fine white-noise
holdouts admitted 0/8 and 0/4. The corresponding one-sided 95% upper bounds
are about 31% and 53% per capture under those fixtures.

At 18 dB in a flat guarded fixture, with +14.0625 Hz carrier offset and
an 18 dB high-pilot-to-DATA ratio, the same IQ missed without assistance
and completed through the measured carrier aid. Both settings completed at
20 and 22 dB on that seed. The native regression also verifies that a separately
offset pair preserves wanted DATA and physical closure with assistance enabled,
that disagreeing pilots yield no carrier estimate, and that a standalone pair
produces no DATA or completion. A separate 18 dB flat fixture at +4.6875 Hz
and a 4 ms declared arrival window missed in coarse acquisition in 0.019 s.
Fine acquisition recovered and closed after scoring 50,757,632 coherent word
hypotheses. This receiver result is scoped to a narrow arrival window.

Qualification still needs rare false-admission calibration over the supported
whole searches, low-power first-word trials, broader spread handling, and live
latency and backlog measurements.
The standard experimental profile leaves FHSS, Helper and cover off. Auxiliary
metadata receive, sub-9 kHz profiles, wider words and wire interoperability
with other implementations remain open. The
[FSK specification](../_appraisal/matrixModem-FSK.md) and the
[detector prototype](../_appraisal/algorithms-matrixModem/detector-ui/README.md)
retain their wider scope.

Run an unpaced native trial from a configured Release build.

```sh
./build.sh test matrix
cmake --build build/dev --target matrix_simulation
build/dev/matrix_simulation --compute cpu --channel diffuse \
  --search-radius 18.75 --ordinals 8 --seed 12031 --en0 36 \
  --ordinal-offset 5 --arrival 0.37109375 --carrier 14.2
build/dev/matrix_simulation --compute gpu --quiet --quiet-advance 32 \
  --search-radius 31.25 --ordinals 16 --no-detector
build/dev/matrix_simulation --compute cpu --channel diffuse --spread 20 \
  --cn0 11.897 --copies 8 --spread-bins 3 --seed 15137 \
  --ordinals 8 --ordinal-offset 3 --arrival .379 --arrival-window .42 --carrier 7.8
```

Compare `cpu`, `gpu` and `automatic` using fixed search geometry and propagation
settings with independent background noise draws. Test unsuccessful acquisition
as well as DATA and quiet completion. Parallel trial jobs
measure independent throughput. Keep one job for a continuous-stream capacity
comparison. Record CPU affinity and cgroup quota, device, driver, complete
wall time and the actual route counts. Use bounded representative workloads
and the [native cloud workflow](triad-performance.md#run-a-native-simulation-on-runpod).

For stage comparisons, use `--projection cpu|vulkan`, `--coherent cpu|vulkan`
and `--fine-search cpu|tensor` under `--compute automatic`. Pin the other
stages to CPU to isolate the route. `--fine-search tensor` needs `--fine-phase`
and enough residual trials in one nearest-bin group. Check the stage's device
assignment count alongside the decisions, elapsed time and full search work.
See the [Matrix accelerator build options](building.md#matrix-modem-accelerators).

### Checks of calculated link settings

A bounded Release CPU simulation used the same one-cell geometry and affine
trials as the link planner. Each wanted capture hid its actual ordinal in an
eight-ordinal menu and started at 0.371 s inside a 0.42 s acquisition window.
Each delivered word also had to close on a scored quiet opportunity.

| Channel | Received C/N₀ | Copies and block E/N₀ | Closed correctly | Base seed |
| --- | ---: | ---: | ---: | ---: |
| Flat | 20.5 dB-Hz | 1, 27.59 dB | 4/4 | 307064 |
| Diffuse, 0.5 Hz / 1 ms | 20.5 dB-Hz | 1, 27.59 dB | 4/4 | 307077 |
| Flat | 20 dB-Hz | 2, 30.10 dB | 8/8 | 306218 |
| Diffuse, 0.5 Hz / 1 ms | 20 dB-Hz | 2, 30.10 dB | 8/8 | 306231 |
| Diffuse, 10 Hz / 6 ms | 19.2 dB-Hz | 8, 35.32 dB | 8/8 | 306252 |
| Same spread, 3 dB more energy | 22.2 dB-Hz | 8, 38.32 dB | 8/8 | 306277 |

The first four rows used ±3.125 Hz carrier search, 0.15 Hz actual carrier,
±100 ppm clock trials, 30 ppm actual clock offset and zero drift. The last
two used ±12.5 Hz carrier search, 9.8 Hz actual carrier, ±100 ppm clock trials,
50 ppm actual clock offset, ±0.08 Hz/s drift trials, 0.04 Hz/s actual drift
and a two-bin spread aperture on each side. The same 19.2 dB-Hz geometry
produced no false DATA or completion in four quiet and four alternate-key
captures (base seeds 306299 and 306312 respectively). The quiet control
also advanced eight seconds. The native executable SHA-256 was
`763f554f47e1235dddd04b6ded4db30794de8f4caae149ebefc5d0b4657646e9`.
Eight of eight across one fixture leaves a one-sided 95% lower bound of
68.8% on that fixture's completion probability. These cases establish a
local simulation check of the planning model and leave rare failures,
unrestricted acquisition and physical channels unqualified.

An additional flat 17 dB-Hz fixture used eight copies and ±1 Hz/s drift
trials. It delivered and closed 4/4 at zero drift and 4/4 at the 0.5 Hz/s
midpoint (seed 307005). That forced setup falls outside the planner's
conservative residual-drift domain. A longer forced 64-copy pair at 14.2
dB-Hz and ±0.18 Hz/s had no trial reports before its 65-second command
limits. These checks do not establish a physical drift cutoff.

### Bounded admission calibration

`python3 tools/matrix-admission-calibration.py --workers 10` checks native
search counts, measures complete opening maxima and freezes each cutoff above
its maximum from 39 independent quiet captures before testing the holdouts.
This is a two-copy, one-ordinal, flat AWGN CPU search over a 40 ms arrival
window and ±3.125 Hz. Single-bin and spread energy share one family maximum.
The coherent ladder provides the other. The relaxed rank bound is 5% over
exchangeable quiet draws marginally over the training experiment. The separate
holdout confidence bounds condition on the frozen rule and this input model.

| Holdout | Relaxed energy 3.60204, coherent 10.67597 | Shipped energy 6.7, coherent 20 |
| --- | --- | --- |
| Quiet noise, 24 captures | 4 false DATA, 0 false completions | 0 false DATA, 0 false completions |
| Unrelated waveform key, 16 captures at 36 dB | 11 false DATA, 3 false completions | 0 false DATA, 0 false completions |
| Wanted word, 8 captures at 22 dB | 7 correct completions, 1 capture with a wrong word | 8 correct completions |

The recorded calibration used separately seeded noise captures and reused the
same alternate schedule for its unrelated-key holdouts. Current invocations use
fresh background draws at the same declared geometry. The recorded shipped
quiet and wrong-key results leave one-sided 95% upper
bounds of 11.7% and 17.1% per capture in their respective fixtures. The wanted
result gives a 68.8% lower bound. The relaxed settings worsened rejection and
also lost a correct completion, so the shipped cutoffs remain in use. These
counts leave the rare false-admission target open. The native Release executable
SHA-256 was `bfa3948316484dc1129bc6a669256f9992107e27e760823f03c9367dedc06749`.
[Presence calibration research](../_ref/algorithms-matrixModem/fsk-presence-calibration.md)

### Reusing fine-phase tone gathers

Fine search with up to 128 tones reuses keyed projections and clip gains within
the same timing, ordinal and nearest FFT bin. Jobs group up to 16 consecutive
residuals. Each residual still evaluates all eight fractional phase trials, all
words and each coherent window at its actual exposure. The shared gather adds
up to 1.5 MiB per active worker at the 128-tone limit. Longer schedules use the
direct CPU scorer. The CUDA residual route uses the same gather boundaries and
trial bank for eligible groups. [Reuse analysis](../_ref/algorithms-matrixModem/fsk-design-study.md#13-computation-and-simulation)

Two ten-worker Release pairs per case, in alternating order on a Ryzen 5 PRO
5650U, measured complete native simulation wall time and process peak RSS.
Both cases used a 4 ms start window, two copies, one ordinal, and the flat
channel model. The wanted case used +4.6875 Hz offset at 18 dB with seed 1.
The quiet case used seed 951031 and no transmitted signal.

| Case | Direct tone gathers | Shared tone gathers | Coherent word hypotheses |
| --- | ---: | ---: | ---: |
| Wanted, ±4.6875 Hz | 2.226–2.261 s | 1.306–1.366 s | 50,757,632 |
| Quiet, ±9.375 Hz | 2.161–2.327 s | 1.304–1.314 s | 44,255,232 |

The routes reported identical maxima and word and completion counts. Peak RSS
increased by 8.2–8.6 MiB across the pairs. This small comparison supports reuse
at these geometries. Broader fine-phase service remains unqualified. A transform
across tone sums may be useful where residual banks are much wider. Compare
short and partial coherent windows, each nearest bin's projections, frequency
endpoints and full-word score normalization when evaluating that route.
[Johnson and Frigo's FFT implementation chapter from 2008, reposted in 2026](https://arxiv.org/abs/2602.23525)

### Scope of the prototype alternatives

| Technique | Finding and applicability |
| --- | --- |
| Walsh–Hadamard additive word search | Direct lookup won at 10 bits in the matched synthetic CPU comparison. The transform won at 16 bits, where full codebook size and concurrent repetitions change the trade-off. [Measured word searches](../_ref/algorithms-matrixModem/fsk-design-study.md#132-measured) |
| Matrix DFT projection | Resident Blackwell batches with 32,768 apertures favored FP16 matrix DFT for the selected tone grid. Smaller 4,096-aperture batches favored the FFT. Concurrent word scoring made the two similar for the larger fixture. The native receiver's smaller aperture tiles and host normalization have a different transfer budget. [Prototype transform batches and scheduling](../_appraisal/algorithms-matrixModem/detector-ui/README.md#reference-strategy-timings) |
| INT8, FP8 and NVFP4 | The corrected 24-bit smoke check recovered the same planted result with INT8 operands and INT32 accumulation. The measured INT8 prototype throughput was below FP16 on its Blackwell workload. A separate NVFP4 projection probe spent more time than FFT plus gather on its padded input, and measured higher noise-only mean power. These results keep lower-precision alternatives candidates for qualified post-isolation work with suitable batch geometry. [Corrected search](../_appraisal/algorithms-matrixModem/search-validity/device-validation.md) · [Precision and throughput comparison](../_ref/algorithms-matrixModem/Fable-5.2/computation-and-simulation-speed.md#exhaustive-block-decode) · [NVFP4 probe](../_appraisal/algorithms-matrixModem/projection-probe/README.md) |
| Raw-history drift and cross-block device queues | Prototype history and queue experiments use different inputs and dependencies. Qualify either with the actual produced projections, all configured trials, bounded buffers and ordered quiet completion before comparing clearance of a live backlog. [History drift fixture](../_ref/algorithms-matrixModem/Sol-6.2/received-history-drift.md#measured-oscillator-drift-fixture) · [Queue transfer and dependency findings](../_ref/algorithms-matrixModem/fsk-reconciliation.md) |

### Bounded Blackwell comparison

The earlier 24-bit research search reached about 60% Tensor Core activity
over its sustained FP16 gather, matrix product and epilogue on a full RTX PRO
6000 Blackwell Server Edition. The product alone delivered 404 nominal TFLOP/s
for that workload. The original search used a smaller physical drift range
than intended. The first correction checked recovery on the physical grid
without measuring Tensor Core activity. A later run measured activity on the
corrected grid, as recorded below. The 24-bit workload and measurements have
a different geometry and timing boundary from the native 10-bit receiver.
[Original benchmark](../_appraisal/algorithms-matrixModem/sub9-fsk-rate/README.md#search_benchcpp-and-search_gpucu) ·
[Corrected CUDA check](../_appraisal/algorithms-matrixModem/search-validity/device-validation.md)

A RunPod allocation had 32 logical CPUs in simulator affinity, a 27.2-CPU
cgroup quota on an AMD EPYC 9555 host, and a full RTX PRO 6000 Blackwell
Server Edition (97,887 MiB, driver 595.112.07). The GCC 13.3 Release build
used FP32 GPU energy scoring and 54 software workers. Times include startup
and the complete simulator and receiver work, with one trial per route.

| Case | CPU | Required Vulkan | Automatic |
| --- | ---: | ---: | ---: |
| Two-copy, 36 dB diffuse DATA, fractional arrival, 14.2 Hz offset, two scored quiet blocks | 0.091 s | 0.493 s | 0.090 s |
| White-noise acquisition over 16 ordinals and ±31.25 Hz, 101 groups | 6.226 s | 6.519 s | 6.096 s |

Every route recovered the expected DATA and physically completed it in the
first case. Every route searched 1,085,952 energy hypotheses without an
admission in the second. Automatic ran 124,251 energy hypotheses on Vulkan
and the rest on CPU in that wider case. Its short-case route stayed on CPU.
Coherent and projection work remained on the CPU. These are bounded cases
on archive SHA-256 `72739b05b1f30dba5b8d32725c60960562fd7cb75075dca60a05d3aaf0d8e0ed`.

Earlier runs with full candidate masks and comparisons against GPU-mapped
position maps hit a 55 s limit on the same wide quiet work. Ordinary host
map comparison let it finish in 19.64 s on an EPYC 9554 host with the same
reported cgroup quota. Reducing result bytes from 140 to 20 per hypothesis
addressed the observed readback cost. The sessions used different hosts,
so their timings do not isolate the effect of each change. The bounded
comparisons leave sustained throughput, other GPU sizes and the actual
256-vCPU target open. The temporary pods were terminated without persistent
volumes.

On December 8, 2026 US Central time, a second full Server Edition device
with driver 595.112.07, CUDA 12.8.93 and a 27.2-CPU quota ran the corrected
appraisal. `search_gpu smoke 512 174 1` recovered the planted word,
frequency and drift with FP16 and FP32 GEMM output, INT32 output from INT8
operands, and cuFFT. `search_gpu sustain gemm 12 512 174 32` processed
2,708 batches of 131,072 candidates in 12 seconds. Eight steady one-second
NVML samples showed 59–60% Tensor Core activity and 99% graphics activity at
526–533 W. This reproduces the pipeline activity with corrected curvature
for the supplied timing offset. It does not measure complete Matrix receive
service. The corrected search source SHA-256 started `5c8e87422f55d2ef`.

The same device also ran the native Release simulator. Each forced and
automatic route scored 1,085,952 energy hypotheses with no DATA or completion
on the documented broad quiet case at seed 81093. Complete times were
6.799 s CPU, 5.733 s required Vulkan and 6.613 s automatic. Automatic sent
365,621 hypotheses to Vulkan. Coherent work remained on the CPU. Four
flat and four 0.5 Hz diffuse captures at 20 dB-Hz and two copies delivered
and closed on every route. Automatic stayed on CPU for these short cases,
where the Vulkan route took about 1.2 s against about 0.25–0.30 s on CPU.
This is one host and one matched trial per broad route. The native source
archive SHA-256 started `d69a8c1f739021c3`. The selected source upload was
3.3 MiB. Both task pods were removed and no persistent volume was allocated.

### Native strategy comparisons on Blackwell

The December 9 comparison used a full RTX PRO 6000 Blackwell Server Edition
(97,887 MiB, driver 595.112.07), with GCC 13.3, CUDA 13.2 and 54 native workers
in the effective 27.2-CPU allocation. Each matched comparison replayed the
same sample stream, generated with a fresh cryptographic background draw.

| Case | Complete CPU time | Complete accelerator or automatic time | Observed work |
| --- | ---: | ---: | --- |
| Quiet acquisition, 32 seconds, 16 ordinals, ±31.25 Hz, 101 groups | 4.938 s | 3.522 s automatic | 1,085,952 energy families and 556,007,424 coherent word scores in each route. Automatic ran 662,586 energy families and 481,105,920 coherent word scores on Vulkan. Neither route admitted DATA. |
| Quiet acquisition, 256 tones, 16 ordinals, ±31.25 Hz, 1-second start window | 0.862 s | 0.865 s required Vulkan coherent | All 17,547,264 coherent word scores and the same coherent maximum. The coherent stage took 0.486 s on CPU and 0.147 s on Vulkan. Startup and the other stages narrowed the whole-run difference. |
| Configured DATA and two scored quiet slots, 64 tones, fine phase | 0.150 s | 0.558 s required CUDA fine search | The same DATA, quiet and completion receipts. CUDA scored 9,412,608 of 9,483,264 coherent word trials. |

The threshold deck disabled energy admission. Both the CPU and the forced
Vulkan and CUDA routes rejected captures adjusted just below the shipped
coherent score of 20 and admitted the expected word just above it. Matching
checks also covered a wrong waveform key with an impulse and a 96-tone
partial-window case. Two additional local CPU pairs exercised sliding
projection on wanted and quiet inputs. They returned the same receipts with
equal work. The quiet projection stage improved slightly, and the complete
pair timings did not establish a speedup.

Nsight identified `nvjet_sm120_hss_mma` in the native CUDA route. The first
device epilogue accounted for 96.9% of GPU kernel time on the 64-tone fixture.
Device matrix preparation and contiguous FP32 rung reductions improved a
128-tone quiet fine search with a 4 ms start window and ±9.375 Hz bank from
19.73 s to 1.92 s. A separate CPU run took 1.11 s. These three runs used
independent fresh noise and scored 88,295,424 coherent word trials each. The
native runs did not reproduce the prototype's sustained Tensor Core
utilization. Native automatic dispatch compares service time before
preferring the CUDA route.

These tests cover one device and short captures. They leave sustained live
capacity and rare false admissions open. The RunPod allocation was removed
without a persistent volume. The initial source archive
SHA-256 started `efd29cec86273ce9` and the final paired update SHA-256
started `6912c77fc1f9c4d3`.

### Matched workload replay with concurrent stages and packed maps

Later on December 9, a full RTX PRO 6000 Blackwell Server Edition (97,887 MiB,
driver 595.112.07, CUDA 13.2) ran the prior native receiver at `d15948fc` and
the updated native receiver with 46 workers on an EPYC 9554 allocation
limited to 23.8 CPUs. The final receiver overlay hash starts with
`c9a27cd8dcce3cf6`. Each test used one fresh cryptographic draw, then replayed
the same samples across routes and builds. Complete time includes receiver
initialization, preparation, and scoring. The temporary RunPod instance was
removed after the tests.

| Matched quiet case | Prior receiver | Updated receiver | Completed public work |
| --- | ---: | ---: | --- |
| 32 seconds, 16 ordinals, ±31.25 Hz, unpaced automatic | 2.849 s | 2.146 s | 720,384 energy families and 368,836,608 coherent word scores in both. The updated run overlapped CPU energy with Vulkan coherent scoring in 50 batches and consumed 17 prefetched FFT rows. |
| Four ordinals, ±18.75 Hz, ±50 ppm clock and ±0.075 Hz/s drift, unpaced automatic | 3.044 s | 2.274 s | 359,424 energy families and 184,025,088 coherent word scores in both. The updated run reused 107,520 interpolated cells across drift trials. |
| 2,048 tones, 16 ordinals, ±9.375 Hz, required Vulkan coherent | 5.252 s | 2.094 s | 672 energy families and 344,064 coherent word scores in both. Coherent stage time fell from 3.327 s to 0.237 s. |

Every pair reached the same scored frontier without DATA admission and
reported matching maxima at the printed precision. The packed long-case
receiver uploaded 256 MiB of maps across the run, half the 512 MiB recorded
by the schedule-banked implementation before packing two entries per
32-bit storage word. Its GPU workspace remained bounded. The CPU-only
long-case run took 1.378 s complete, so the forced Vulkan speedup does not
make it the preferred route for this short search.

In the separate 3× wall-time replay, 61,200 of the 102,400 samples were
already queued at startup. Active receiver time fell from 2.367 s to
1.984 s. Elapsed time fell from 4.450 s to 4.413 s because the test
scheduled the last chunk. Both receivers cleared to the same 101,824-sample
scored frontier. This fixture characterizes bounded backlog and leaves
sustained live-radio capacity unmeasured.

The CUDA FFT and selected-bin DFT routes recovered the expected word and
preserved the ordered quiet and completion receipts. In the 64-tone
threshold fixtures, energy admission was disabled and the same input
was tested just below and above the coherent cutoff of 20 for Vulkan
coherent, CUDA fine phase, cuFFT and matrix DFT. CPU and accelerator
admission decisions and receipts agreed. Nsight Systems identified
`nvjet_sm120_hss_mma` kernels in the aligned DFT route on the guarded
128-position fixture. This establishes native Tensor Core execution in
projection and does not estimate sustained Tensor Core utilization.

On a separate phase-varied DATA capture, forced Vulkan coherent scoring
matched CPU receipts for four words, two message completions, and
reacquisition across a sample gap. Vulkan executed all 34,816 coherent word
scores and both routes reached the same scored frontier.

An interference holdout added an exact-bin 1,400 Hz tone outside the search
band to the same near-threshold capture. CPU FFT and forced FP16 matrix DFT
agreed through 277 times the background noise RMS amplitude. At 2,769 times
noise RMS, CPU FFT retained and admitted the word at 20.082 while the raw
FP16 route scored 13.156 and missed it. The score was too low to trigger the
near-cutoff CPU confirmation. This result restricts raw-input matrix DFT to
explicit selection while dynamic range is unqualified.

The corrected pair-only CUDA fine search evaluated the same 81,988,608
coherent word trials as the previous CUDA path on matched 128-tone quiet
input. It took 1.925 s complete against 1.858 s for the previous CUDA path
and 0.935 s for CPU on that host. The smaller intermediate matrix did not
improve complete time in that comparison. Ordinary live link plans still
use coarse acquisition.

### Conditioned Tensor Core DFT and transform assignment

A second December 9 run used a full RTX PRO 6000 Blackwell Server Edition
(97,887 MiB, 595.112.07, CUDA 13.2). Default worker count was 30 for this
allocation. The source overlay used for the matched scheduler replay starts
`93e6be101650`. Each test replayed the same cryptographically generated samples
through the before and after receivers. The comparison starts from the first
split implementation with immediate device probes and independent held-cell
FFT rows. It measures the cold-probe and held-cell revisions separately from
the earlier packed-map and affine improvements above. The test pod had no
persistent volume and was removed after qualification.

| Quiet replay | Earlier automatic receiver | Updated automatic receiver | Scope |
| --- | ---: | ---: | --- |
| Hopping, 30 workers, four ordinals, ±9.375 Hz | 0.507 s | 0.178 s | The 0.180 s CPU-projection control showed that cold GPU FFT setup dominated the earlier assignment. |
| Four cells per tone, 30 workers, four ordinals, ±9.375 Hz | 1.160 s | 0.088 s | The later receiver avoided cold setup and reused 23,040 normalized apertures within its CPU projection route. |
| Hopping, four workers, one ordinal, ±9.375 Hz, 20 s acquisition window | 1.419 s | 0.617 s | The later receiver still tried one 1,024-aperture CPU/cuFFT split, then used the faster measured solo. The CPU-projection control took 0.609 s. |

All paired arms preserved the scored frontiers and coherent trial counts,
with no DATA admission on these quiet captures. CPU and GPU projection now
have separate mixed-route receipts, so projection rows do not inflate energy
hypothesis counts. The elapsed improvement is dominated by deferring device
setup. An early dense shared CPU spectrum bank made held-tone projection
slower, from 0.0209 s to 0.0656 s on the matched input. The final worker-local
ring and measured dispatch took 0.0195 s on the same CPU-projection control,
with essentially unchanged complete time. On a separate held waveform the
CPU shared 5,376 apertures, while cuFFT processed 17,536. Both delivered the
same DATA and completion receipts.

For the calibrated near-threshold word, the compensated matrix route and
CPU FFT delivered the same DATA and quiet completion. The clean matrix
assignment used 128 apertures and no conditioning fallback. With 100,000
amplitude blockers at 1,400 Hz and 1,406.25 Hz, respectively, 64 of 128
apertures went through cuFFT before scoring and both routes still recovered.
A 1,403.125 Hz blocker plus an impulse produced no DATA admission in either
route. Direct comparison of selected bins,
including wraparound, found a largest complex difference around `3e-8` of
the input L1 norm on the well-conditioned apertures. Nsight identified
SM120 `nvjet_*_mma` kernels in the corrected matrix route. The profile
establishes execution of Tensor Core kernels and leaves utilization unmeasured.

Matrix readback on the 1,080-aperture broad fixture fell from cuFFT's
8,847,360 bytes to 6,281,420 bytes with the compensated route. Its warm
wide fixture took 0.814 s complete compared with 0.817 s for forced cuFFT
and 0.811 s for Automatic. The hopping and held-tone runs likewise showed no
consistent complete-service gain. Automatic keeps FFT and sliding routes
while the compensated route remains an explicit comparison.
[Numerical analysis and primary sources](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#conditioning-a-tensor-core-projection)

### Ready work on two Blackwell adapters and a restricted host

A December 9 RunPod run used two full RTX PRO 6000 Blackwell Server Edition
devices with 97,887 MiB each, driver 595.112.07 and CUDA 13.2. The native
receiver source starts at `8eeae53e1b3f` plus the ready-work overlay. CPU
affinity limited the timed receiver to two logical CPUs and four software
workers. These are tests of an uneven CPU/GPU allocation on that server.
Laptops and integrated GPUs have different cores, power and memory sharing.

Each row compared the same fresh cryptographic-noise capture across routing
arms. Times cover `Receiver::push` through the scored frontier, including
in-push calibration and any setup triggered there. Eager Vulkan construction
before `push` is excluded. With construction included, the one- and two-GPU
arms of the nonhopping run took 1.61 s and 1.09 s, respectively.

| 16-ordinal, ±31.25 Hz unsuccessful acquisition | CPU only | Automatic | One Vulkan adapter | Two Vulkan adapters |
| --- | ---: | ---: | ---: | ---: |
| Nonhopping, 72,408 samples | 13.89 s | 3.16 s | 0.349 s | 0.277 s |
| Hopping, 49,504 samples | 7.27 s | 7.27 s | 6.82 s | 6.76 s |

The nonhopping arms each finished 288,960 energy hypotheses and 295,895,040
coherent word scores, with the same frontier and no DATA. Both GPU UUIDs
completed distinct portions. Automatic assigned 243,105 energy hypotheses
to Vulkan and used both GPUs for coherent work. Its CPU startup and
comparison work still left a large gap to forced Vulkan. In the hopping
capture, Automatic used the Vulkan-energy/CPU-coherent overlap for 19
batches. CPU coherent scoring remained the limiting stage. A separate
configured capture recovered the same DATA word and closed at the same
scored quiet slot on CPU and Vulkan. An explicit Automatic one-adapter
control reported assignments from exactly one UUID.

Matched lookahead controls preserved receipts and the scored frontier in
four-cell acquisition and a configured two-word episode. The four-cell
fixture used 553 cached rows, including repeated use, from 336 prepared
apertures. The two-word fixture prefetched 26 rows and used 24 of them,
with a 128 KiB peak, before both arms closed on the same quiet slot. The
cache peaked at 1 MiB on the larger fixture. Both short captures took
roughly the same in-push time with and without lookahead. A push ending
exactly at a block boundary exposed no future samples for lookahead.

### Bounded Tensor Core DFT qualification

The native INT8 route recovered the near-cutoff word and scored physical
quiet in the clean, even-bin blocker and odd-bin blocker captures. It
preserved the negative result with the off-bin blocker and impulse. The
matched clean capture used 128 bounded apertures with no conditioning
fallback. Each strong-blocker capture routed 64 apertures through cuFFT,
and both DATA and uncertain bounds used exact receive scoring. A
separate six-block noise-only check exercised certification with a raised
coherent cutoff. The tested draw certified all six quiet blocks. An earlier
draw with the ordinary cutoff required exact replay of both blocks and
preserved the reference decisions. Kernel profiling identified
`nvjet_sm120_bii_mma` for INT8 products. It did not measure Tensor Core
utilization.

In warm one-adapter replays with four logical CPUs and eight workers, the
rolling nonhopping case took 0.037 s with cuFFT and 0.046 s with bounded
DFT. The latter needed 12 exact confirmations. In the hopping geometry
the two routes took 0.250 s and 0.253 s, and all 12 bounded tiles certified
without exact confirmation. A cold cuFFT comparison had overstated the
matrix advantage. Automatic can measure the bounded route for eligible
warm groups, including its fallback cost. In an 8-ordinal, ±18.75 Hz hopping
replay with four workers, Automatic tried 640 cuFFT rows and 512 bounded
DFT rows. It certified one bounded tile, reached the same frontier as the
CPU-only run, and preserved its negative decisions. It took 5.54 s of push
time against the CPU's 4.74 s. The probe establishes automatic discovery,
with a measured service cost on this capture. The warm forced comparisons
remain the direct measurement of the projection alternatives.
[Numerical analysis](../_ref/algorithms-matrixModem/fsk-gpu-routing.md#bounded-integer-leaves-in-production)

The representative verification for that run also covered the Ryzen 5 PRO 5650U
CPU with 24 software workers. A configured flat-path capture delivered DATA
and physical quiet completion. A 10-second, eight-ordinal unsuccessful
acquisition took 4.34 s complete at the stated wide thresholds (80 for both
scores). Local Vulkan enumeration exposed only software rendering. RunPod
offered the RTX 4090 through a future-availability subscription during
that run. The dual-device test pod used disposable storage
and was removed. The reciprocal scheduling path that prepares later FFTs
on Vulkan while CPU coherent scoring runs did not report work on these
captures. Its performance remains unqualified.

### Hopping and paired ready groups on desktop Ada

A December 9 native Release build from `6cd4f22e` plus the paired-group
and adapter overlay ran on a full RTX 4090 desktop (24,564 MiB, driver
595.112.07, CUDA 12.8.93). Both Vulkan and CUDA executed on the physical GPU.
The host reported an AMD EPYC 75F3, a 13.6-CPU cgroup quota and a 62 GB
memory limit. The GCC 13.3 receiver used four software workers pinned to two
logical CPUs for the matched timings. Two acquisitions used independent
cryptographic noise captures and all routing arms in each acquisition
shared its samples.
Both searches covered 16 ordinals over ±31.25 Hz in 49,504 samples. All
arms executed 150,700,032 coherent word scores, reached sample 48,960, and
produced no false DATA. Values are `Receiver::push` wall times in seconds.

| Routing | First capture | Second capture |
| --- | ---: | ---: |
| CPU, one group at a time | 7.39 | 6.92 |
| CPU, paired groups | 6.74 | 6.85 |
| Automatic, paired groups | 2.72 | 2.71 |
| Vulkan, one group at a time | 0.331 | 0.315 |
| Vulkan, paired groups | 0.272 | 0.268 |

Including receiver construction, the second capture took 6.94 s, 6.87 s,
2.73 s, 0.432 s and 0.398 s for the corresponding arms. Automatic scored
109,930,496 coherent word trials on Vulkan. An earlier routing configuration
took 3.23 s with 98,793,472 such trials on the device. Short-run timing
variation and a different noise draw limit that comparison. On a paired
configured test with an elevated energy cutoff, Vulkan and CPU recovered
the same two hopping DATA words and completed on the same scored quiet slot.
Direct Vulkan tests also matched CPU on changing hop phase, a final
singleton, a tie and a flat input.

An independent continuation kept the same receiver open after a 49,504-sample
calibration prefix, then pushed another 28,000 samples. The prefix took
2.70 s in Automatic and 0.292 s with forced Vulkan. The suffix took 0.276 s
and 0.298 s respectively. Both arms scored all 154,140,672 suffix coherent
word trials on Vulkan, reached sample 77,248, and published no DATA. This
separates the substantial first-push comparison cost from warm backlog
service on that geometry.

The CUDA bounded DFT now admits 128 apertures per chunk when the 24 MiB
workspace fits the measured cuFFT plan, with 64 as its smaller staging
shape. It queues each upload and its dependent kernels on the same stream
without a redundant wait. The Ada regression passed the clean and strong
blocker weak-word fixtures. A separate impulse fixture remained negative and
all six quiet tiles in the quiet check were certified. In a warmed two-ordinal hopping
replay, cuFFT took 0.065 s and bounded DFT 0.071 s. The latter processed
6,016 rows and certified all 12 ready tiles without exact replay. An
independent draw had the same ordering (0.075 s and 0.079 s). The route
remains eligible for Automatic's measured comparison with exact projection.
On a separate eight-ordinal hopping fixture, Automatic projected 3,072
rows through cuFFT and 2,048 through bounded DFT. Both bounded tiles
certified quiet and neither needed exact replay. The receiver reached the
requested acquisition bound without admitting DATA.
Nsight Compute identified the integer GEMM kernel but the host denied
performance counter access. These Ada runs do not measure utilization
comparable to the sustained 24-bit Blackwell appraisal.

Single-device forced Vulkan projection attributed 16,064 rows to the RTX
4090 UUID. Cold plan creation dominated that short run. A separate explicit
CUDA FP16 fine-search capture attributed 5,529,600 of 5,606,400 fine
coherent word trials to the RTX 4090 and reached DATA and quiet completion.
Native CPU-only checks covered group ordering, stale blind results, partition
boundaries and gaps. Temporary host stubs exercised four-device coarse and
fine dispatch, ordered output and failure recovery. Projection selection tests
exercised distinct solo routes and ranked combinations. These control checks
do not qualify physical multi-device throughput. This run could obtain one
RTX 4090. The previous two-Blackwell result applies to the previous coarse
implementation. Three or four physical GPUs, cross-stage contention, laptop
RTX 4090, RTX 4060 Ti 16 GB and integrated GPU service remain unqualified.
RunPod confirmed removal of the disposable RTX 4090 instance. It had no
persistent volume.

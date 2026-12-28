# Matrix field observations and interference replays

This note summarizes pre-existing local research; it does not report a new
experiment or an independent replication. The recordings are valuable because
one actual weak Matrix message was recovered from audio containing a bright,
persistent line, and because several controls did **not** improve. The recorded
results support investigation of front-end conditioning. They do not establish
an all-purpose filter, the source of the lines, calibrated sensitivity, a
live automatic-acquisition probability, or the role of low-precision compute.

## Provenance and limits

The principal source is the [JO-97 interference analysis](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/interference.md),
with [the pass record](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md),
[seven-run decision log](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/analysis/JO97-filter-replays.txt),
and [per-window table](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/analysis/JO97-filter-windows.tsv).
The decision log reports hashes of the input streams and native receiver binary,
receiver decisions and parameters. The original [compressed audio](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/captures/NMjo-01.adpcm),
[packet timing](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/captures/NMjo-01.tsv),
[dial commands](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/captures/NMjo-01-dial.tsv),
and [predicted track](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/orbits/NM.orbit)
are present in the local research archive. Their presence was checked for this
note; their hashes, reconstruction, numerical results, and original receiver
binary were not independently rerun or verified here. The paired comparison is
an offline receiver replay of a real reception, not seven independent passes.
The treatment choices, alignment, and receiver settings were informed by the
same recording, so this is development evidence and cannot be a held-out
qualification set. The archive includes demodulated audio, not calibrated RF
I/Q; analog compression or clipping before its capture cannot be reconstructed
from it. The log reports no clipped samples in its decoded audio check; that
alone does not exclude upstream analog or digitizer overload.

In this note “observed” means *reported in the cited research/log*, not measured
anew. “Inference” marks what might follow, and is not a measured causal proof.

## JO-97: a useful matched-input comparison

The second JO-97 example used about 400 s of audio from a public receiver at
Alamogordo, New Mexico, in the 28 December 2026 UTC pass. The transmitted
profile was a 61.44 s word at 3.125 baud and 62.5 Hz spacing, six copies,
followed by five scored quiet observations. The archived field analysis states
that all seven native receiver replays used the same aligned material,
satellite tracking, search settings, common fine frequency shift and two CPU
workers, with no reported input gaps. The common timing and carrier correction
were determined offline. “Raw” still includes existing receiver processing;
it means no *additional* experimental conditioning.

| Additional treatment | Reported DATA | Reported message outcome |
|---|---:|---|
| None | No DATA | No complete receipt |
| Band taper plus per-frame energy normalization | No DATA | No complete receipt |
| Centered-history spectral weighting | Score 13.45922 | Correct text; five quiet observations |
| Past-only spectral weighting | Score 13.22255 | Correct text; five quiet observations |
| Rejection following a previously measured ground-frequency line | Score 10.68442 | Correct text; five quiet observations |

The DATA cutoff was 9.05708; those scores are receiver decision statistics,
**not dB** and not a direct link-margin estimate. Two other time-frequency
weights also completed: one scored 13.06944 and another scored 9.30771, close
to cutoff. The cited report defines all weights, FFT geometry, smoothing,
normalization and overlap-add details. The centered estimate uses future
frames and is noncausal. The past-only example excludes frames overlapping the
current input, but the earlier frames overlap each other and the original
experiment used normalization based on the complete excerpt. A deployable
stream would need bounded state, startup behavior, realistic level estimation,
and measured latency. The separate line-rejection test used a line frequency
measured before DATA: it is a useful targeted control, **not automatic line
discovery**.

The field research reports float32 FFT and cumulative-magnitude arithmetic
with double frame-energy accumulation for the spectral preprocessing; the
replay log describes the received complex float32 inputs. This example
therefore shows a failure and recovery in a path that did not require FP16 or
integer Tensor Core arithmetic. It does not establish that lower precision is
irrelevant to other receivers or rule out dynamic-range loss elsewhere. In
particular, agreement or disagreement across precision formats at matched
input and settings has not been established by this comparison.

### The line and the wanted signal can cross

In half-second Hann-window measurements outside modeled retunes, the source
analysis places the JO-97 line near 145,870,365 Hz before and during DATA,
about 30 dB above the median spectrum in the analysis band. This is a peak to
spectral-median ratio for that receiver, window, and spectrum: it is **not** a
calibrated RF power, a broadband interference-to-noise ratio, or a general
population statistic. The reported line persisted outside the scheduled DATA
and was approximately stationary in estimated ground-RF coordinates, while it
moved through the Doppler-corrected baseband. Its source remains unidentified.
The companion pass summary and interference report differ slightly in their
reported JO-97 after-DATA median (365 versus 369 Hz in the last three digits);
these are approximate replay-bin estimates, not an established sub-hertz
frequency calibration. See the underlying stripe table and measurement rules
before assigning significance to this discrepancy.

The archived analysis compared 471 selected interior 64 ms windows when the
predicted line and wanted tracks were separated by more than 62.5 Hz and away
from retunes. The strongest bin was near the predicted line in 405 raw windows
versus zero after centered weighting; it was near the predicted wanted tone in
35 versus 320, respectively. The median wanted-neighborhood peak **relative to
frame median** fell from 19.81 to 13.84 dB, even while its contrast against
the line improved. The field report treats these as mixture diagnostics, not
an isolated wanted-signal attenuation measurement.

For 21 selected interior windows within 31.25 Hz of the predicted crossing,
the peak near the wanted track fell from a median 25.01 to 3.63 dB relative
to the frame median under centered weighting. Desired and nuisance energy
coincide there; these mixtures cannot reveal how much loss belongs to each
component. **Inference:** attenuation that improves overall decoding may also
remove wanted evidence, especially when a real Matrix tone remains on a
frequency as long as the interference estimator's history. A filter cannot
classify a signal safely just because it is bright or persistent. Test
crossings with a separately known injected desired component and retain
uncertainty about signal-preservation in these real mixtures.

The line's apparent trajectory depends on coordinate system. Logged dial plus
measured audio estimates a ground RF frequency; subtracting the satellite
frequency prediction makes a fixed ground line sweep across the tracked frame.
A truly fixed audio artifact behaves differently as the dial changes. Both
coordinate hypotheses have to be tested, and timing and retune delay are
estimated rather than physically perfect.

## TO-108: dramatic improvement at one alignment, weak at another

The [27 December TO-108 field study](../../satellite/Astra-6.3/measurements/to108-matrix-20261227/README.md#replay-and-controls)
reports that neither Fort Worth nor New Mexico produced a confirmed DATA word
from the actual attempted transmission, with or without the experimental
filter. The study also lacked independent evidence that the transponder was
relaying the intended signal during DATA. Failure cannot therefore be assigned
to interference or even to the receiver alone.

The same authors injected signals **into the recorded backgrounds in memory
after timing and Doppler correction**. For a nominal 25 dB-Hz on-state level,
a 2 s on / 5 s off gate, two sites and three phases, one frequency/delay setup
improved from 0/6 complete correct results unfiltered to 6/6 filtered. A second
frequency/delay and two-phase setup improved only from 0/4 to 1/4. Removing its
imposed 0.1 Hz/s drift did not change that outcome. Trials reused the same two
noise records; the on-state level's noise reference was the total normalized
capture power divided by 3,780 Hz, including interference. These figures are
paired exploratory results, not independent estimates of a field success
probability or a calibrated RF C/N₀ sensitivity. Because injection happened
after capture, it cannot reproduce clipping, AGC, or nonlinear interaction
between a real desired signal and an interferer in the original radio chain.
The [28 December pass](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md#why-the-two-bright-lines-look-alike)
also found no corroborated TO-108 return despite additional searches and
conditioning. A visually improved spectrum is not proof of a recoverable
payload.

## RS-44: conditioning, alignment, acquisition and completion interact

The [26 December RS-44 receiver comparison](../../satellite/Astra-6.3/measurements/rs44-matrix-20261226/README.md#receiver-comparison)
used 1.28 s tones and 31.25 Hz spacing, a materially longer hold than the
JO-97 profile. With the New Mexico recording, attenuation alone found no DATA;
a +406.25 Hz center adjustment alone recovered words 2 and 3; the adjustment
plus attenuation recovered words 2–4. A narrower search with missing lead-in
represented recovered all four. New York supplied the last quiet observations
for the combined completion; no one recorded site provided both all four words
and the entire quiet interval. The outcome was an offline recovery, not a
complete prospective single-site operation. The known-message informed
initial alignment, even though subsequent ranking and receiver replays did not
receive expected payload values as input. Filtering, center error, hypothesis
budget, onset and missing samples must be studied separately before assigning
a gain to any one change.

A late-start control produced plausible incorrect text after normal quiet
completion. This highlights a separate failure from spectral discrimination:
quiet observations can close a message without proving that its beginning was
received. The [24 December RS-44 record](../../satellite/Astra-6.3/measurements/rs44-matrix-20261224/README.md#what-the-native-replay-recovered)
also discusses an early closure under a different geometry. A mitigation that
removes valid signal evidence or maps unknown/missing coverage to apparent
silence could worsen this risk. Neither source proves that the added filter was
the sole cause of the observed truncation.

## Terrestrial control: an apparent filter benefit can reverse

The prior [terrestrial HF/VHF/UHF native-receiver study](../../satellite/Astra-6.3/hf-matrix-replay.md)
injected coded Matrix words into captured radio backgrounds. For its 21-dial
holdout subset, it reports 241/336 correct recoveries for the revised native
receiver, 240/336 for a cold research spectral filter on the original coherent
receiver, and 244/336 with a warm prefix. On the 432.174 MHz subset the
corresponding counts were 16/16, 12/16 and 16/16. In other subsets the
spectral alternative performed better, including 10.131 and 10.136 MHz.
These are paired counts on reused recordings and geometries, not independent
on-air probabilities; warm and cold have different prehistory, and the native
and spectral routes use different receiver conditioning. Their contrast does
not isolate a single algorithmic difference. It does establish a concrete
counterexample to treating added unconditional conditioning as a demonstrated
universal improvement. The experiment reports no wrong receipts in the cited
brief controls, which are far too few to prove a low false-alarm rate.

## What the evidence does and does not justify

1. **Supported for these records:** conditioning can change a same-input
   decision from a miss to recovery; the line-rejection control and past-only
   weighting are useful candidates for further independent comparison. Some
   treatments have documented failures or signal-crossing damage.
2. **Still unknown:** line source, analog/ADC headroom at capture, how often
   each effect occurs, true wanted-component loss at crossings, performance on
   fresh recordings and long-hold/overlap cases, false completion rate, and
   full computational cost. A fixed-frequency track alone does not identify a
   local oscillator birdie, lighting device, another transmitter, or common
   source of two lines.
3. **Prioritized next evidence:** matched fresh recordings with radio gain,
   clipping/overload indicators, filter placement and timing, paired processing
   with both no-conditioning and established receiver paths, and injected
   wanted components at line crossings and adjacent clean frequencies. Observe
   full messages, wrong words, acquisition, physical completion, and complete
   receiver throughput. Where possible measure before the suspected overload
   stage; software after a clipped or compressed stage cannot recreate the
   unrecorded information. Keep training/tuning passes separate from holdouts.

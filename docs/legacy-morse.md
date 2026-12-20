# Legacy Morse reception

The [practice page](legacy-modem.md#morse-practice) gives two independent
readouts. The first learns straight-key timing in **Auto** (the default)
or classifies key events at a chosen speed. The
other uses the ordinary signal browser on the 8 kHz audio returned by the
[simulated cable](#simulated-and-physical-loopback), including inter-element
gaps and the quiet tail. It receives no answer
from the key-event classifier. The [ITU timing convention](https://www.itu.int/rec/R-REC-M.1677/en)
provides a useful starting point. Off-air recordings also include
channel and extraction effects. See the
[timing appraisal](../_ref/decoder-Morse_code/Astra-6.3/01-sending.md#tempos-modern-off-air-measurements)
for the sample limits. Agreement on an ideal pattern cannot establish
accuracy for arbitrary manual keying.

The native Morse receiver measures the selected audio carrier in overlapping
10 ms Hann windows every 5 ms. Three phase-aligned observations also give
a more selective 20 ms measurement. This adds 5 ms of lookahead for edge
timing. Neighboring frequencies supply a local noise comparison. Tune the
carrier to the received tone. One earlier 60 Hz mismatch prevented copy.
In independent timing fixtures at 8, 20, 35 and 50 WPM the current
receiver copied the test phrase at 0, ±10, ±20, ±30 and ±45 Hz error
and missed it at ±65 Hz. This does not imply a fixed passband. The
spectrum browser discovers and selects carriers separately.

## Historical SOS search

The [live detector and optional historical search](legacy-modem.md#look-for-a-morse-sos) use the
monitor's 8 kHz samples. The [international distress signal](https://www.navcen.uscg.gov/annexiv-international-distress-signals)
is one nine-element group. With [ITU Morse timing](https://www.itu.int/rec/R-REC-M.1677/en)
it lasts 23 dot units, with 15 keyed and eight quiet. Separately keyed
letters with conventional spacing last 27 units. The receiver also
accepts unequal or word-length pauses inside a possible call. It checks
for longer surrounding pauses to avoid matching a substring of a word.
It needs quiet samples after the signal. A cut-off recording can miss.
There is no transmission, automatic reply, text recognition shortcut or
test-message exception in this search.

Ordinary reception can independently print `SOS`. It
recognizes the exact joined nine-mark group and also reads separate
letters. The waterfall places the three characters at their respective
third, sixth and ninth key-ups for the joined group. A tenth mark in the
same group invalidates that reading. Only the separate acoustic detector
can give a call the special white display and signal estimate. It uses
pauses on each side of the call, so preceding and following words are
allowed. Decoded text from any mode is insufficient to raise an alert.

Live reception runs the envelope and mark checks below by default.
The historical option adds the regular timing search, carrier projection
of weak candidates and repeat combining. It revisits retained audio,
including samples previously examined only by the live detector. Both
paths use the same bank of transforms and suppress overlapping reports
on nearby frequencies. The worker keeps up to 8192 recent intervals
per segment for this purpose. Disabling historical search saves the
weak-pattern work while leaving live detection running.

Each continuous capture retains up to 2,097,152 mono floats (8 MiB) in
memory, including when the option is off. A single worker advances through
at most 250 ms of that audio per step, checking for new input in between.
Excess history expires. A discontinuity resets partial evidence. The
ordinary receiver, FT history and practice display do their own decoding.
Only the live monitor publishes SOS alerts. With no Legacy view open,
it borrows existing capture samples for SOS and spectrum history alone.
The UTC estimate uses the segment's initial capture clock and first mark
index. It inherits the host clock error and input latency. System clock
changes during an uninterrupted capture do not redate that segment.

The search covers the Legacy Morse tuning range, 150–3750 Hz. Five Hann
analyses share each real FFT across the band, with hops from 4 to 64 ms.
Two envelope thresholds fit the lengths of nine marks and eight gaps
for variable hand timing. This path checks both boundary dots over their
expected widths, since a short noise peak can cross an envelope threshold.
The independent regular search covers 16–512 ms dots before refinement.
The duration fit covers approximately 18–650 ms. These ranges do not
guarantee reception at those speeds.

### Timing a hand-sent call

The earlier fit divided the total length by 23 or 27. That made a
pause for thought change the estimated speed of every mark. A five-dot
pause (the duration of S) or seven-dot word space could invalidate a
clean call. [ARRL practice broadcasts](https://www.arrl.org/code-practice-files)
illustrate how the element clock can differ from overall speed. The
[timing audit](../_ref/decoder-Morse_code/Astra-6.3/10-timing-audit.md)
and [TEMPO study](https://doi.org/10.1088/2634-4386/ae84f7) also motivate
testing variation in mark lengths separately from pauses. Those samples
do not establish the distribution of inexperienced distress keying.

The envelope detector now omits the two pauses between triplets when
estimating the clock. S, O and S contribute five, eleven and five units.
Each intervening pause may extend to 14 dots or two seconds, whichever
is longer. This is a limit on joining unrelated fragments. When either
pause exceeds 1.8 dots, require about 4.25 dots of surrounding quiet on
the same carrier. A continuous prosign can repeat after a shorter gap.

When taps inside each triplet are uneven, a second fit uses the
median duration of the six short marks. It requires three distinctly
longer marks in the middle and comparable tone power. It can also use
the next finer time resolution if a wider FFT window merges noise into
a mark. The thresholds are empirical.

* A straight-key sender can hold one dash much longer than the other
  two. The median dash must still fit within five dots. The longest can
  reach 2.5 times the median dash, with the allowed maximum bounded
  between five and eight dots. For a hold over five dots, check the
  carrier in sliding 0.4-dot windows inside the mark. This can reveal
  two separate dashes that merged in a longer FFT window.
* With short gaps inside all three groups, either change of key can
  have a longer pause. With longer gaps, look for two distinct letter
  spaces. Check for a competing letter break inside a triplet, as in
  `EIOS`. For steady tapping, compare the six intervals between key-down
  events within the triplets. The onset times can keep the beat even
  when the silences after dots and dashes differ. Extend the surrounding
  guard to cover at least the shortest gap between dots.
* After the lower gate has been quiet for half a second or 16 FFT
  hops, whichever is longer, let the old peak decay faster. Otherwise
  a quieter call on the same frequency can fall below both gates.

A series of separate letters E and T can be acoustically indistinguishable
from hesitant keying. The weak repeat search below keeps its two regular
rhythms to limit false matches.

### Combining weak SOS patterns

The regular search uses a sliding, clipped spectrum to propose carriers.
It compares keyed and quiet intervals at 41 dot lengths per resolution
for each of the two rhythms. A weak final dot no longer vetoes a proposal.
The three long dashes refine the frequency. A running complex sum over
the original samples then lets the receiver try nearby start times and
speeds cheaply. Each trial measures the tone amplitude at every dot,
including the spaces and surrounding quiet. A sustained tone across the
dashes helps reject sidebands caused by the edges of much stronger signals.

Before deciding, the receiver retains up to 512 candidate envelopes.
It aligns as many as six separate calls of the same form, within 5% of
the newest dot duration. Adjacent carriers must agree within the larger
of 3 Hz and 0.18 divided by dot duration in seconds. The intervening gap
can vary from about two dots (four for spelled letters) to 13 dots.
Candidates from overlapping FFT windows cannot count as repetitions.
An earlier reported group ends the chain. No ordinary Morse decode,
prior alert or shared carrier phase is required.

For each copy, divide amplitudes by the mean over its 15 keyed units.
Accumulate squared amplitude deficits at each keyed position and squared
leakage at each quiet position. This keeps an over-strong dot from
compensating for a missing one. Check each position and the separation
of the outer dots from the loudest gaps. A repeat can supply additional
support for a boundary dot. The receiver labels the newest contributing
copy once, on its original sample clock. Strong individual calls remain
independently reportable. Each FFT bank admits at most four expensive
refinements per eight hops. Crowding, large changes of speed or pitch,
very weak individual proposals and extended pauses can all lose calls.

This follows the [Matrix history analysis](../_ref/algorithms-matrixModem/Sol-6.2/received-history-design.md)
on retaining soft observations before a hard decision. Work on
[periodic signal folding](https://arxiv.org/abs/2004.03701) motivates
aligning repeated patterns. Here each start is estimated independently
because the operator controls the pause. [Covas and Prix](https://arxiv.org/abs/2503.22504)
show how variable power and gaps affect a different class of segmented
searches. Neither study establishes SOS thresholds. The empirical tests
below exercise changing phase, amplitude, gaps and small frequency drift.

This separates the [advantage of assuming precise timing](https://www.pa3fwm.nl/software/rscw/algorithm.html)
in weak signals from [observed hand-key and channel variation](../_ref/decoder-Morse_code/Astra-6.3/06-machine-evidence.md).
Repeated looks in [overlapping windows](../_ref/decoder-Morse_code/Astra-6.3/12-window-selectivity.md)
are correlated. The general [matched-filter correlation analysis by Morrás et al.](https://arxiv.org/abs/2209.05475)
also cautions against counting adjacent detections as independent evidence.
Its Gaussian model does not give a Morse false-alarm rate. Overlapping
reports on the same carrier are merged here.

The reported number uses a sine and cosine least-squares fit at a
common refined frequency. Each mark has independent phase and amplitude.
Exclude the edges, sum the fitted energy over the mark interiors and
divide by the remaining energy in those **same samples** before taking
`10 log10`. For the regular search, estimate the fitted noise in the nine
marks from the eight intervening gaps and subtract it from the tone
estimate. This assumes roughly stationary noise at the carrier. The
denominator includes all other audio in the real 0–4 kHz band. The dB
estimate uses just the displayed copy, excluding any detection gain
from repetition. For measured envelope edges, trim up to half a dot
at each end of a mark, retaining at least the middle third. The wider
acquisition fit remains unchanged. The display rounds
to whole dB and caps at ±99. An ideal synthetic tone can reach that cap.
Interference, clipping, fading and a poor timing fit can bias the estimate.

### Single-call baseline on 19 December 2026

Before adding repeat integration, trials used the compiled C++ receiver on the local Ryzen
5 PRO 5650U with GCC 14. They fed independent 8 kHz PCM from
[`legacy_morse_fixture.hpp`](../tests/legacy_morse_fixture.hpp) with
white Gaussian noise (RMS 0.08), a 2437-sample lead and random 270–3470 Hz
carriers. Each cell had equal numbers of joined and separated calls,
each with and without the fixture's deterministic timing variation. A hit
had to land within 5 Hz. Each transmission counted at most once. Seeds
201278 and 364917 were used during development. The table shows a fresh
holdout (MT19937 seed 2118443). There were no duplicate or wrong-frequency
alerts across these three runs.

| WPM | −15 dB | −10 dB | −5 dB | 0 dB |
| ---: | ---: | ---: | ---: | ---: |
| 6 | 16/16 | 16/16 | 16/16 | 16/16 |
| 15 | 2/16 | 16/16 | 16/16 | 16/16 |
| 30 | 0/16 | 12/16 | 16/16 | 16/16 |
| 50 | 0/16 | 3/16 | 16/16 | 16/16 |

At 30 WPM and −10 dB the individual duration fit alone found 7/24 in
development. The final combined search found 21/24. A permissive rhythm
test produced 33 extra labels on a 400-message ordinary-traffic run.
Checking neighboring bins across the group reduced that to one. A stronger
key-down to key-up contrast requirement for rhythm-only matches removed
that alert and a false match in the [40 m recording](../tests/fixtures/legacy/WIKIMEDIA.md).
At 15 WPM and −15 dB this cost six detections, from 22/24 to 16/24.

A further test with missing or extra elements and embedded letters
still triggered 51 alerts in 432 noisy cases. Fifty came through the
regular-rhythm search. Confirming individual units and checking the
boundaries every eighth of a dot gave zero in those 432 cases (18 and
30 WPM, 951.37 Hz) and zero in a second 432 (15 and 33 WPM, 1682.8 Hz).
Both included −10, −5 and 0 dB trials with even and uneven timing. This
reduced 15 WPM reception at −15 dB to 7/24 on the development set.
Revisit that trade-off with both weak calls and neighboring patterns.

That single-call detector raised no alerts on two runs through the
[400 supplied examples](../_appraisal/decoder-Morse_code/exampleMessageList/README.md)
at 30 WPM, +10 dB and 18 WPM, 0 dB with timing variation. The stress
rendering used three-unit gaps for both letters and words. It also raised
none in 222 seconds of existing 8 kHz Legacy audio fixtures. These small,
selected samples cannot establish field reliability. They include no
independently confirmed off-air distress call. The regression
[`legacy_sos`](../tests/test_legacy_sos.cpp) checks the two patterns,
impostors, full-band power, independent recordings and history wrap.
`legacy_morse_channels` checks joined calls at 15 and 30 WPM through
the measured cable and speaker/microphone models without added spread,
with ordinary Morse as a negative control. These are offline simulations.
`gui_legacy_sos` uses an input-only microphone fixture and detached capture.

### Repeat search checks on 19 December 2026

The same host and compiler ran an offline, audio-only comparison. Each
entry below counts sequences with at least one report within 5 Hz and
overlapping at least half a real call. Each column has 48 sequences.
The middle row uses the same input and final single-call processing with
the loop over prior observations disabled.

| Search | One call | Two calls | Four calls |
| --- | ---: | ---: | ---: |
| Earlier single-call search | 15 | 19 | 23 |
| Revised search with pooling disabled | 14 | 20 | 26 |
| Revised search with pooling enabled | 14 | 25 | 30 |

These were continuous prosigns at 15 and 30 WPM, each at −17, −14 and
−12 dB relative to full-band Gaussian noise of RMS 0.06. Each cell used
eight MT19937 streams, with seed 1357066 + 100000 × WPM − 1000 × dB +
variant (0–7). Carriers were random in 380–3380 Hz. Every mark started
at an independent phase. Even variants used a five-dot repeat gap. Odd
variants varied mark and gap lengths by up to 3%, repeat gaps from three
to seven dots, level by ±1 dB and carrier by 0.32 Hz per repeat. Counts
at different repeat lengths share prefixes. They are paired comparisons,
not independent estimates of field sensitivity.

Pooling added nine detections on identical full-length audio. Across the
96 repeated sequences the complete search gained 15 and lost two compared
with the earlier receiver. There were no wrong-carrier, misplaced or
duplicate reports in this comparison.
At 30 WPM and −17 dB even four repeats yielded zero of eight. Isolated
call sensitivity also varies. In a separate 192-call development check
(seed 7526342, 32 variants per cell), the earlier search detected 54.
A strict worst-gap check reduced that to 41. Letting a full match take
precedence over a competing partial fit and accepting strong evidence at
both boundaries recovered ten, for 51. The largest remaining loss was
at 15 WPM and −12 dB (27 vs 31). Recheck both isolated and repeated calls
when changing thresholds.

The [permanent regression](../tests/test_legacy_sos.cpp) also tests
separately keyed letters. For both rhythms, four copies at 15 WPM and
−16 dB yield one alert. Keeping any one copy and all the original noise,
clearing between groups, or disabling pooling yields none. Streaming
in 137-sample chunks and searching retained audio agree on the reported
sample interval, carrier and SNR.

An early arithmetic average let strong marks compensate for missing
marks and produced 16 alerts in 48 mixed negatives. Checking per-position
deficits, the spaces and sustained dash energy addressed that failure.
Noise could also split a dash or supply a missing edge dot. Checking
the minimum resolved mark and gap and the power over each outer dot
reduced those errors. The final search gave zero alerts in 360 repeated
near-misses (including shortened, omitted, added and embedded elements)
and 288 mixed cases (alternating errors, two carriers, noise and steady
tones). These were development checks. The fresh comparison above also
included 160 negative sequences of four groups each, at −9 or −14 dB.
The earlier receiver produced eight alerts in seven sequences. Both
revised configurations produced zero. Both sets of 432 single-group
near-misses and both renderings of the 400 ordinary traffic examples
also remained clear. These samples cannot establish a false alarm rate
for continuous monitoring.

The desktop build at that stage passed all 43 Legacy tests, including the
independent FT8/FT4 history checks, and all 26 shared contract tests
with the web worker. The standalone SOS regression passed with GCC
AddressSanitizer and UndefinedBehaviorSanitizer (leak checks disabled).
No distress call was transmitted over the air.

### Practice reception checks on 19 December 2026

The earlier receiver missed word-spaced practice audio even on a
simulated cable. The [monitor test](../tests/test_legacy_monitor.cpp)
now supplies [rendered practice audio](../tests/legacy_practice_sos.hpp)
to an independent monitor, including Auto, the straight key and the
dot/dash buttons. It checks both streaming and enabling the search later.
The [channel test](../tests/test_legacy_morse_channels.cpp) also passes
practice through the measured cable and speaker/microphone models.

In an offline paired check, ten keying patterns at 800 Hz used Auto or
15 WPM, with pauses of 400–900 ms between groups and 80–450 ms inside
them. On the same saved audio from the two measured paths, the earlier
search found 0/20. Removing only the inter-letter pauses from the speed
estimate found 7/20. The independent hand fit found 19/20. Allowing the
finer time resolution recovered the remaining room case, where a wide
window had extended the first dot. The revised search rejected 20/20
controls, including extra letters on either side. Three fresh noise
draws each gave 20/20 detections and no alerts in four embedded controls.

In one of those cable trials the first edge moved 64 samples earlier.
Including part of the attack in the residual gave readings of +57, +30
and +57 dB on the three draws. Measuring farther inside each mark gave
+57, +55 and +58 dB on the identical samples. Corresponding room readings
were +11, +10 and +10 dB after the change. These are relative audio
estimates, not calibrated RF power or a bearing.

The permanent high-SNR regression applies a 20 ms rise to the first
straight-key tap at +55 dB and shifts the same audio by 2 ms. The old
measurement read +50 and +55 dB. The revised readings must stay within
2 dB of the injected level and within 1 dB of one another.

An independent 15/30 WPM timing check at 0 and +10 dB with even and
uneven keying found all 96 standalone calls and rejected 88 controls.
Two noise levels applied to all 400 supplied ordinary messages at 22 WPM
gave no alerts. All 43 Legacy checks passed. The focused SOS test also
passed AddressSanitizer and UndefinedBehaviorSanitizer with leak checks
disabled. The subsequent high-SNR test addition passed in the normal
build. These bounded checks used no radio, physical microphone
or independently recorded emergency. They cannot establish the chance of
receiving an arbitrary hand-sent call.

### Repeated practice on one carrier

A subsequent waterfall image showed ordinary S, O and S labels on one
burst and a white alert on another. The image suggested a longer first
dash. It did not supply audio or exact edge times. The
[practice fixture](../tests/legacy_practice_sos.hpp) approximates this
rhythm with a 380 ms hold followed by 172 and 199 ms dashes. At 700 Hz
the ordinary browser read `SO S`. With the same sidetone shifted from
0 to 31 ms in 1 ms steps, the earlier SOS fit missed 6 of 32 placements.
Small changes in FFT alignment put the longest dash on either side of
the five-dot limit. In a separate Auto button replay, the ordinary
browser read `SOS` while the dedicated fit rejected a measured 256 ms
letter gap against a 266 ms threshold. Both letter gaps were longer
than every inner gap. The revised search passed all 32 shifts of each
of these two examples and a steady-beat example at both 700 and
983.25 Hz.

The [independent monitor test](../tests/test_legacy_monitor.cpp) now
feeds four separate practice calls through one capture at 700 Hz.
It checks each carrier and original interval in both streaming and
late-enable searches. The last call has 15% of the earlier amplitude.
The [waterfall test](../tests/test_gui_legacy_plots.cpp) checks that
two triggers on the same carrier retain distinct badges and hit targets.
The [measured-path checks](../tests/test_legacy_morse_channels.cpp)
include the held-dash rhythm on both cable and room simulations.

Offline comparisons on the local Ryzen 5 PRO 5650U used the compiled
practice controls and independent 8 kHz receiver. With Auto buttons
and randomly varied pauses (40–200 ms inside groups and 80–560 ms
between them, subject to the keyer's minimum gap), the previous search
found 56/80 calls. The first revision found 71/80. Allowing up to 2.4
dots for short inner gaps with an independent check for a competing
letter break gave 80/80 and 80/80 on a second draw (MT19937 seeds 1357
and 48913). These were two draws from the same timing model. In a
separate test of two calls per capture, eight button beats (120–480 ms)
and 16 pairs of added pauses per beat gave 170/256 detections before
the change and 256/256 after it. The input continued through at least
one second of actual silence after the last rendered tap.

In a separate check with six calls per capture, four practice pitches
from 700 to 1111 Hz, varied onset, rate, holds and gain, the revised
search found 334/336 calls without duplicates or wrong-carrier alerts
(seed 88744). Two misses involved an elongated dot in the first S.
Before the common rate change, these dots lasted 132 and 133 ms,
compared with shortest dashes of 160 and 147 ms respectively. The
hand fit still requires the shortest dash to be at least 25% longer
than the longest dot to limit ambiguous matches.
Detection required the right end time within 100 ms and frequency
within 8 Hz. This timing model and the selected levels do not describe
the distribution of novice senders.

Allowing a longer hold alone incorrectly joined two dashes in 30/36
four-dash controls with a 0.35-dot interruption. Checking the tone
inside the hold gave zero alerts in 144 trials with interruptions of
0.35, 0.5, 0.75 or one dot. The revised detector rejected all 120
steady-button sequences with an extra dot at either end and all 240
competing letter groupings with 12% timing variation. All 400
[ordinary examples](../_appraisal/decoder-Morse_code/exampleMessageList/morse.txt)
rendered at 22 WPM with 12% timing variation and white noise at
−5 and +15 dB gave zero alerts across 800 replays. These are offline
controls. They do not qualify off-air reliability or identify whether
an alert is a real emergency.

The rebuilt desktop passed all 43 Legacy checks. The web-worker
configuration passed all 26 shared contract checks. The focused
SOS test and detector also passed AddressSanitizer and
UndefinedBehaviorSanitizer with leak checks disabled.

## Acoustic timing

Room reflections can keep tonal energy above a sensitive envelope threshold
after key-up. That lengthens marks and shortens the following gaps. The
[retained path review](../_ref/decoder-Morse_code/Astra-6.3/03-radio-path.md)
explains why these paired errors can come from the channel and detector.
Its [implementation comparison](../_ref/decoder-Morse_code/Astra-6.3/07-implementation-options.md)
recommends testing additive edge delays alongside clock variation.

The receiver compares two envelope thresholds using the same coherent
measurements. The higher threshold rejects room tails. The lower threshold
can preserve a carrier weakened by destructive interference. Startup fitting
uses mark lengths of one or three dots and gap lengths of one, three or
seven dots. A shared edge offset extends marks and shortens gaps. The
offset ranges from a 10 ms shortening to an extension of 85 percent of a dot
with a 202.5 ms cap.
The selected timing model runs alone after acquisition. Auto uses the
same duration fit with zero acoustic offset for direct key events.

### Stable tones and room noise

Two more timing candidates reuse the complex carrier measurement. A tone
that keeps its phase across marks can be separated from some reflections
whose phase differs, even where their amplitudes look similar. Rotate a
moving reference by the expected phase advance, project onto that direction
and use separate switch-on and switch-off thresholds. Also try averaging
seven phase-aligned 5 ms hops for a less noisy reading of longer marks.
Subtract the extra three hops of delay when positioning that reading on
the waterfall. The shorter path retains gaps that can vanish in the average.

The receiver checks alignment and timing support before using either
projection. When the envelope readings agree and their timing fits better,
keep that evidence. In particular a keyed oscillator can restart its phase
at every press. A strong in-phase echo can also survive projection.

If neither envelope reading has a supported rhythm, give the smoothed
reading up to another 500 ms to finish measuring gaps. Long marks can
already defer selection for up to four seconds. When both envelopes lack
support the smoothed reading normally requires 70 percent aligned energy
instead of 80 percent. There is one fallback for strong, isolated fading
tones. When both envelopes are ready but neither has a supported rhythm,
a supported smoothed fit with both dots and dashes can prevail if a
majority of the marked energy is aligned. This avoids switching to a
fragmented envelope when a small carrier offset moves the alignment
just below 70 percent.
This recovered the 8 and 35 WPM alphabets in one [microphone
recording](validation.md#untuned-morse-practice-reception-19-december-2026).
See
the [receiver alternatives](../_ref/decoder-Morse_code/Astra-6.3/07-implementation-options.md)
and the [window analysis](../_ref/decoder-Morse_code/Astra-6.3/12-window-selectivity.md).
[Fldigi's CW documentation](https://www.w1hkj.org/FldigiHelp/cw_configuration_page.html)
also describes automatic amplitude thresholds and the dependence of
filter width on speed. [Prawda's 2025 room study](https://arxiv.org/abs/2501.01206)
reports sensitivity of measured room responses to environmental changes.
Neither reference specifies thresholds for this receiver.

### Fading and delay spread

The important comparison is between the **shortest gap** and the combined
duration of the delayed paths, room ringing and receiver filtering. A dot
lasts 1200/WPM ms. At 8 WPM a 35 ms reflection leaves much of a 150 ms
gap clear. At 35 WPM that same delay spans the entire nominal 34 ms gap.
Even a strong signal can lose the distinction between two dots and a dash.
Conversely, Doppler can rotate the received phase during a single long
dash and destructive interference can split it into apparent dots. Sending
more slowly helps with delay, while coherent averaging still depends on
the time over which the received phase remains stable.

The two power readings reuse the receiver's existing carrier measurements.
One averages three overlapping short-window **powers**, preserving energy
through rotation between observations. Its lower release threshold lets a
mark continue into a fade. The other uses the selective carrier power at
each hop, which can retain gaps lost to smoothing. A stronger neighboring
carrier also calls for the selective measurement. These readings compete
with the original envelope and phase readings during acquisition. They
require a strong, locally dominant tone and evidence for both dots and
dashes. An isolated group of equal marks still uses the earlier detectors.
Only the selected timing decoder continues after acquisition.

On a reverberant path the two amplitude thresholds can disagree even
when the carrier estimate is within a few hertz. A uniform prefix can
also fit faster dashes after power integration has stretched the marks.
If this reading lacks support, keep the power fit open for more evidence.
When the envelopes do not corroborate one another, a promising narrow
power fit can use the remaining acquisition time, including when the
integrated fit has already finished. Two close envelope fits with the same
edges can still resolve a dash-only prefix. The existing prefix, silence
and overall deadlines still apply. This uses the same six readings and
no new frequency search.

After a long pause resets the clock, limit the four retained power peaks
to 20 dB above the local background estimate. An old loud signal could
otherwise hide the first characters of a weaker reply on the same pitch.
Clearing the peaks completely also admitted neighboring traffic in the
multi-station recording. Keep the measured noise and neighbor history.

When fitting power edges, a nearly closed gap gets at least one dot in
the error denominator. Otherwise a 5 ms edge discrepancy could outweigh
many accurately timed marks. After lock, debounce depends on the fitted
gap after ringing. A fragment shorter than half a corrected dot can wait
up to a dot for the mark to resume. A confirmed transition keeps its
original timestamp. The integrated reading also removes one hop of delay
when reporting mark ends to the waterfall. The carrier search can group
multiple peaks of an isolated spread signal using the existing spectrum.
It keeps sub-bin phase refinement when the estimated center moves less
than one FFT bin.

The [radio path appraisal](../_ref/decoder-Morse_code/Astra-6.3/03-radio-path.md#hf-propagation)
and [RSCW's detector description](https://www.pa3fwm.nl/software/rscw/algorithm.html)
motivate separating carrier phase, keying and timing. RSCW assumes a
regular machine clock. [Zhang, Willems and Huang (2015)](https://doi.org/10.1002/ett.2921)
study noncoherent on-off keying including slow Rayleigh fading. Their
capacity results do not establish Morse error rates or these receiver
thresholds. The [matched audio checks](validation.md#morse-reception-through-spread-19-december-2026)
include the observed limits on long echoes and fast keying.

### Deciding when to publish the first letters

The [review of Bell's experiments](../_ref/decoder-Morse_code/Astra-6.3/06-machine-evidence.md#bells-successive-studies)
describes a reason to delay decisions. A duration that is ambiguous in
isolation may be clear in context. The native receiver uses a bounded
comparison of timing fits. No expected words or callsigns enter decoding.

* Keep up to 128 edges per detector. Search dot lengths from 20 to 600 ms
  (60 to 2 WPM) with a coarser grid beyond 240 ms, limited by the
  longest mark seen. Score completed marks and gaps. A long open silence can
  prompt a decision but has no known length in dots.
* Compare the best fit with the best **different reading** of the prefix.
  Several nearby speeds that give the same dots, dashes and spaces count
  as one reading. Try after six, nine and twelve marks, or after 400 ms
  of quiet. A clear mixed pattern such as `K` can finish before six marks.
  A single tap followed by 400 ms of quiet cannot establish a slow speed.
  After six marks, an explanation needing a large positive echo offset
  or no internal gaps pays a soft penalty. This limits runs of spurious
  fast dashes on jittery dots. Keep the original allowance for shortened
  marks, fading and disagreeing envelope gates. A uniform, unsupported
  prefix can wait for the nine-mark fit. If uniform marks could be a
  run of fast dashes, or if two apparent dots needed a positive echo
  correction, allow up to nine observed mark lengths of quiet within
  the same 4.35-second ceiling. This can bring the first mark of a
  slower second word into the estimate.
* Bound the wait for ambiguous evidence at twelve marks or 400–4350 ms
  of quiet, scaled to the longest mark. Two unlike marks with a convincing
  internal gap can finish after three dots or 400 ms, whichever is longer.
  A supported group of dashes can use the same wait. Allow five dots
  for a group of equal dots with no letter boundary.
  The two audio thresholds can
  require up to another four seconds to agree on readiness. Replay the
  saved edges once. Timestamp each letter at its measured last key-up,
  so a batch of delayed letters still follows its original audio.

Scores and margins are heuristics. A weak preference for 20 WPM can
decide a tie. Four dashes separated by three-unit letter gaps at 60 WPM
give exactly the same keying as the four dots of `H` at 20 WPM. A fixed
practice speed or a later mixed pattern can supply missing context.
Auto straight-key practice favours a single exercise character in a short
isolated group of equal marks and gaps. Audio has no practice-specific
answer or speed hint and can choose the faster reading.

The [timing audit](../_ref/decoder-Morse_code/Astra-6.3/10-timing-audit.md#ratios-and-spread-within-groups)
found similar median dash/dot ratios in two differently selected samples
(2.947 and 3.033), yet their 90th percentiles were 3.290 and 5.011.
The [2026 TEMPO study](https://doi.org/10.1088/2634-4386/ae84f7) and the
[decoder design comparison](../_ref/decoder-Morse_code/Opus-5.5/01-decoding-approaches-and-implementation-options.md)
motivate testing variable mark lengths and spacing separately. Timing
annotations alone cannot validate a detector working from microphone audio.

[Farnsworth practice](https://www.arrl.org/files/file/Technology/x9004008.pdf)
can lengthen character and word spacing while preserving the element
clock. Limit the influence of long gaps on that clock. When there are
at least two boundaries and the shortest is between 4.3 and 6.5 dots,
place the word boundary halfway from that gap to seven dots, and scale
the message threshold by that shortest gap divided by three. If the
mark clock settles first, two later gaps in the same range can establish
stretched spacing when no shorter character gap has appeared. This
covers the tested six-dot letter and fourteen-dot word gaps.
It cannot infer every spacing style from a short prefix.

### Hand-key spacing

The [gap audit](../_ref/decoder-Morse_code/Astra-6.3/10-timing-audit.md#gap-evidence-with-privileged-timing-information)
found an inner-gap 99th percentile of 1.547 dots and a character-gap
first percentile of 2.052 in a filtered sample with known boundaries.
Their tails overlap. A fixed two-dot cutoff can split a hesitant `S`.
Moving that cutoff later for everyone also joins close letters. The
[optical Morse clustering study](https://www.mdpi.com/2076-3417/10/4/1227)
supports considering separate duration groups. Its optical detector and
distribution assumptions do not establish thresholds for radio audio.

* At startup compare the conventional fit with a clock estimated from
  median mark lengths. With both dots and dashes, their difference gives
  an estimate of two dot lengths even with a common edge delay. Apply
  this alternative to audio only when both thresholds agree on the
  edges within 10 ms. Otherwise a long echo can look like hand spacing.
* Repeated unusually long inner gaps can move the boundary toward the
  next longer group. A short isolated group of similar marks can contain
  a single hesitation. With mixed marks a single hesitation needs a
  consistent mark clock and a separate, clear letter pause. The candidate
  inner gaps must be under 2.55 dots.
  This is a heuristic. Shortened letter gaps can cross the same boundary.
* A steady tapping rhythm needs a separate check. With 80 ms dots and
  240 ms dashes, a press every 320 ms leaves 240 ms of silence after a
  dot but only 80 ms after a dash. Estimate the beat from the lower
  quartile of intervals following dots. This reduces the effect of one
  rushed press and of long character spaces. Require at least three
  matching intervals, including both mark types, plus
  evidence of a separate, longer character space. Set the two cutoffs
  independently. An ordinary word break alone cannot establish this
  rhythm. Auto key contacts and the audio receiver use the same test.
* Bound the cost of a held dash in the initial fit. Once both mark
  classes are present, a dash can last up to eight dots. Beyond 4.5
  dots it carries no weight in the speed update. The ordinary clock
  now moves 12 percent toward each new estimate, falling to 4 percent
  on the fading path. This trades some response to acceleration for
  stability under irregular keying.
* For keying with ordinary inner gaps, use the last 64 completed
  pauses to follow compressed spacing. Measure short and medium medians
  independently, then use their geometric mean to separate elements
  from letters when the letter spacing contracts. Look for a longer group
  before lowering the word threshold. Two internal gaps and two close
  character pauses can identify a short first word. With irregular timing
  avoid interpreting two slightly long letter pauses as a new word rhythm.
  An individual long pause cannot change the speed of the marks.
* Some operators shorten the pause after a dash much more than the pause
  after a dot. Compare the medians of up to nine recent character-sized
  pauses per mark type in that same window. Require at least five of
  each and a difference exceeding 0.45 dots before permitting an earlier
  boundary after a dash. Expire the evidence even if subsequent pauses
  fall outside the candidate range.
* For an unassigned group of five to nine marks, consider one missed
  break. The longest internal gap must last at least 1.45 dots, exceed
  the next longest by at least 25 percent and give two known characters.
  Keep valid punctuation intact. Unresolved groups print as `?`.
  This is a timing estimate and can still misread a malformed character.
* With a consistent short-gap rhythm, two well-separated character gaps
  or one character gap followed by a
  six- to eight-dot word gap can establish ordinary spacing. In that
  case allow up to 2.55 dots before committing a character. Otherwise
  a single hesitation after a clean `CQ` can immediately teach the
  decoder shorter letter spacing, splitting the rest of the dots.
  Once established, look for continuing evidence from clear letter
  or word gaps. Hesitations can become numerous enough to pull down
  the median without changing the actual letter or word spacing.
  For more variable hands, shortened letter gaps overlap the same
  interval. Test the spread of the short gaps after trimming the outer
  sixths. Avoid stretching the cutoff when that spread reaches 0.24
  dots. Where ordinary word gaps already exist, require compressed
  letters as well before lowering the word threshold.
  No transcript or dictionary enters the fit.

Separating tone and silence learning also appears in work on
[adaptive Morse input](https://www.sciencedirect.com/science/article/abs/pii/S0378475400001804)
and [variable timing ratios](https://pubmed.ncbi.nlm.nih.gov/11001520/).
These input studies do not establish radio thresholds. See the
[straight-key and recording checks](validation.md#slow-and-irregular-morse-19-december-2026),
[ordinary practice measurements](validation.md#ordinary-morse-practice-19-december-2026)
and [cable and irregular keying checks](validation.md#ordinary-morse-on-the-cable-and-irregular-keying-19-december-2026)
for the limits of these choices.

Merely raising the old gate from 9 to 30 percent of recent peak power fixed
selected ringing cases but failed strongly cancelling echoes. A low gate
with offset fitting recovered cancellation but could merge real gaps in
decaying room echoes. Comparing both interpretations addresses those
opposing cases. A cold detector requires 15 ms marks. A supported fast
clock with a dot below 30 ms can accept 10 ms of measured tone where
one hop was lost at each edge. Reject very short spikes relative to
the fitted clock. Accepting all such short marks let noise through.

## Simulated and physical loopback

For interactive practice the monitor worker runs the calibrated cable at
48 kHz with signed 16-bit playback and capture, measured gain and shaped
noise. Both sample-rate converters and the channel keep their state across
successive marks and idle time. Changing the stream starts a fresh path.
The filtered samples supply both the plot and the signal browser. The keyer
and optional headphone output run independently of that work. Suite controls
such as Acoustic worst leave this practice path unchanged.

The typed example uses the same alphabet as the Morse transmitter and the
[standard spacing](https://www.itu.int/rec/R-REC-M.1677-1-200910-I/en)
of one, three and seven dots within letters, between letters and between
words. The preview groups marks for reading. The key timer follows completed
audio pulses. The decoder receives neither the grouping nor the selected
speed. This lets the operator compare the example with a manual attempt.
A [Morse tapping study](https://pmc.ncbi.nlm.nih.gov/articles/PMC6944339/)
used audible examples and visual timing feedback for one word at several
speeds. That task measured rhythm reproduction and leaves open how well
practice on a particular phrase transfers to general reception.
The [indexed summary of a 2026 observational study](https://pubmed.ncbi.nlm.nih.gov/42574304/)
reports higher accuracy with visual cues in self-directed Morse text entry.
Only the summary was available for this review. That association cannot
establish that a visible translation improves unaided listening on the air.

The [Morse tests](legacy-modem.md#test-the-morse-receiver) use one
practice alphabet schedule and sidetone renderer. Live loopback scores
timed detections from the running input monitor. Simulation advances
on processed sample counts in a separate worker. Its spectrum browser
receives only the resulting 8 kHz audio and the Console squelch setting.
It searches continuously through all the speeds in a round. The expected
text, pitch and mark times are for scoring only. Both paths allow two
seconds of processed audio after the last mark for late detections.

The application connects the practice stream to the [measured
48 kHz audio paths](channel-models.md#measured-audio-cable-budget).
It models signed 16-bit playback and capture, preserves resampler,
room, spread and noise state across blocks and drains the physical
tail. The Fast profile supplies sample geometry. The selected PCM
budget determines signal and noise levels. Fast's lock-loss timeout
and expected-SNR noise are both inapplicable here.

All nonzero [Fast spread choices](channel-models.md#measured-speakers-and-microphone-budget)
use a complex signal for the two time-varying paths. The simulator
applies fractional delays at 48 kHz before conversion back to 8 kHz.
At 300 Hz, the lowest practice pitch, a 129-tap Blackman-windowed
Hilbert filter at 48 kHz would give only 0.606 quadrature gain. The
769-tap filter gives 0.9998 there. A 4096-point overlap-save transform
keeps the workspace independent of round duration. Compensate the
384-sample filter delay on both components before applying path delays.

The speaker calibration describes one measured room response. Even
with fixed equipment, [repeated room measurements](https://pubs.aip.org/asa/jasa/article/156/2/1017/3307918/Short-time-coherence-between-repeated-room-impulse)
can change over time. [Movement in a room](https://www.frontiersin.org/journals/signal-processing/articles/10.3389/frsip.2024.1426082/full)
can also change the response. The additional 35 ms, 0.5 Hz spread is
a selectable stress condition. Neither paper sets those parameters or
predicts a particular operator's microphone results.

## Checks on 18 December 2026

The deterministic native regression includes direct playback, a 40 ms echo
at gain 0.8, an opposite-phase echo at gain 0.8, and eight 16 ms spaced echoes
whose amplitudes decay by 0.72 per reflection. It retains delayed tails and
continuous Gaussian noise after the final letter. Short letters, repetitive
letters, callsigns and a pangram exercise the actual transmitter and receiver.
Separate cases cover mild gain change, an adjacent tone, noise preceding a
message, the last E and an unkeyed neighboring carrier. These are constructed
audio cases and supply no measured room sensitivity.

A separate native diagnostic reused the existing measured ALC257 room
response from `src/fast/room_calibration.hpp`, converting its 48 kHz FIR to
8000 Hz with the shared native resampler and preserving its tail. Both
receivers decoded `HELLO WORLD` and `CQ TEST 73` through that retained response
with fixed added Gaussian noise. The older FIR alone did not reproduce the
physical failure below. It remains evidence for its measured path and does
not describe every later microphone or room state. The Legacy modem
library remains independent of Fast. The application now shares the
48 kHz channel for the simulation described above.

Three short physical tests used the local Ryzen 5 PRO 5650U laptop's default
ALC257 speakers and internal microphone at the existing 95 percent speaker
and 32 percent microphone settings. Two native Legacy Session instances ran
transmission and reception. The same logical 8000 Hz capture was then fed
to the original and revised receivers. At most 20 seconds of PCM existed in
memory, was cleared after comparison, and was never saved.

| Application transmit gain | Message | Original receiver | Revised receiver |
| --- | --- | --- | --- |
| 0.18 | `HELLO WORLD` | `TTTT T TTT TTT  T  TT TTT TT` | Exact |
| 0.18 | `CQ TEST 73` | Exact | Exact |
| 0.07 | `HELLO WORLD E` | Exact | Exact, including final E |

The first recording contained 81,200 samples and reached absolute PCM peak
0.500641. The other two contained 73,600 and 84,600 samples. The final test
selected the higher gate with a 60 ms dot and a minus 5 ms edge offset.
Its timing residual was approximately 0.000001 against 0.106458 for the lower
gate. Those scores compare this detector's explanations and are not calibrated
probabilities. ALSA printed default-device fallback warnings, while playback
and capture completed successfully.

Separate live repeats used two native Session processes with the browser
observing the same input as the tuned receiver. Both displayed `CQ TEST 73`
at gain 0.07 and `HELLO WORLD` at 0.18. That second capture reached full
scale. In a final test with the selectable **10%** TX volume, **1500 Hz**
and **Normal** squelch, both paths copied `HELLO WORLD` exactly. The
browser estimated 1501 Hz and the 82,600-sample input peaked at 0.547791.
This is a useful starting level on this laptop. The application's general
100% default was left unchanged. Full-volume speaker playback was not
tested because the quieter setting had already reached full scale.

The earlier acoustic-only Morse regression passed in 0.328 seconds wall time
and 0.327 seconds user CPU time in one local optimized run, before the
independent multi-station recording was added. This small test is not a
complete multi-modem capacity measurement. The three physical transmissions
establish this local correction on that occasion. Different rooms, echoes
that erase a full gap, clipping, microphone processing, frequency error and
competing stations can still prevent correct copy. The fixed room regressions
and these observations do not establish universal Morse compatibility.

## Separating received transmissions

Ordinary Morse word spacing remains a space. A new mark after at least one
second and twelve fitted dots of quiet starts a new received row. With
stretched spacing the twelve-dot threshold scales as described above. The pause
is measured from the previous mark's end, with the fitted edge correction.
The newline appears before the next received word. Trailing quiet alone
does not add a speculative empty row. The separation survives a long idle
interval that causes clock reacquisition. The clock is fitted afresh for
the next transmission, allowing a different sender speed.

A supported mixture of dots and dashes can release the speed estimate
after twelve fitted dots and 750 ms of silence. This lets a fast sender
slow down between exercises. The **one-second** minimum for a new row
still applies. Compare the first new key-down with the previous end,
even if learning the new speed delays publication past that deadline.

Data Pump ends a Morse transmission with a quiet gap of at least 1.2 seconds
and fourteen dots. This includes a guard for detector timing and room tails,
so two immediately consecutive local sends remain distinguishable. Ordinary
word spacing inside the draft remains seven dots. Trailing whitespace does
not remove the final transmission gap. The tests concatenate two complete
transmissions, including after a 40 ms echo and at different capture offsets.

A live two-process check on 18 December used consecutive `CQ TEST` and
`HELLO WORLD` sends with no operator pause. The built-in speakers and
internal microphone remained at 50% and 32%. Data Pump used 10% transmit
gain, a 1500 Hz carrier and Normal squelch. The tuned receiver and the
simultaneous spectrum monitor each returned exactly 19 bytes, including
one LF between the messages and none at the end. Sampled capture peak was
0.559143 with the short-window receiver. Repeating the same two sends after
adding selective reception gave identical text on both paths and peak
0.476776. Neither run reported monitor loss. The test used two native
Session processes and the receiving process's Monitor. It saved no audio. This measures
one acoustic path, independently of the GUI text rendering tests.

This is an observed pause rule. Morse has no universal message-length field,
and very deliberate pauses or unusually slow spacing can also start a new
row. Tests distinguish normal seven-dot word gaps at 8, 20 and 50 WPM from
two- and twelve-second pauses between separate native transmissions. Paired
8-to-40 and 40-to-8 WPM transmissions check reacquisition after the pause.

## Beacon identification

The [Winnipeg WG recording](../tests/fixtures/legacy/WIKIMEDIA.md#nondirectional-beacon-wgs16le)
starts with about 5.8 seconds of continuous tone. A first mark longer
than 2.4 seconds lies beyond the supported slow dash plus the modelled
echo. Discard it before fitting the identifier. Defer the word separator
until a real letter follows, since the tone can resume after the ID.
At 2 WPM a seven-dot word gap spans 4.2 seconds. The browser allows a
five-second gap in energy and up to 30 seconds of active acquisition
before retiring a silent or unproductive Morse candidate. The shared
track limit still applies.

The recording also has a strong second harmonic. At first publication
the browser checks for a stronger fundamental at one half, one third or
one quarter of the candidate frequency. Only plausible pairs need the
extra projections over at most two seconds of 32 ms blocks. Require
phase coupling, correlated amplitude envelopes and at least four shared
keying transitions before discarding the weaker copy. Recheck later
text so a different sender can use that frequency. Independent stations
with different keying can survive even at an exact octave. Coherent,
synchronously keyed sources may be indistinguishable from distortion.

## Independent recording and overlapping stations

The full [Wikimedia 40 m CW recording](https://commons.wikimedia.org/wiki/File:2022-11-06_0204_40_Meter_CW.ogg)
by Dr vulpes is retained as a derived 8000 Hz mono fixture under CC BY-SA 4.0.
Its [attribution, license and conversion record](../tests/fixtures/legacy/WIKIMEDIA.md)
accompanies the file. The 245,145 samples cover 30.643125 seconds without a
selected-signal crop. There is no independently verified complete transcript.
Tuned native reception at approximately 1607 Hz contains repeated fragments
`K9JM 228 U`, `K5TQ` and `69 NM`. Reception at approximately 1999 Hz contains
`NR 308 A K7NT` and `EWA`. Those are literal decoder observations. Remaining
characters include errors, and the regression checks partial reception.

Without hints about carrier or text, the automatic browser found the
fragments `K9JM 228 U` around 1607 Hz and `K7NT` and `EWA` around 1999 Hz.
At 1513 Hz a nearby signal produced ambiguous characters. The recording
cannot establish a count of correctly identified stations.

On each 512 ms observation the browser examines at most eight peaks.
It mixes 64 successive 8 ms intervals to baseband for each candidate.
Alongside the square-law peak test, it can now use energy concentrated
within 40 Hz of a peak relative to the 500 Hz neighborhood. A strong
distant sound can dominate the mean of the squared spectrum even
when the keyed tone is distinct. An unconfirmed Olivia or Contestia
decoder can cover much of that passband, so only a confirmed one
can veto a tentative Morse proposal there.
For complex interval sums z, the ordinary narrow-carrier route requires
`abs(sum(z)) > 0.85*sum(abs(z))`
and `sum(abs(z))^2 > 16*sum(abs(z)^2)`. A 0.82 phase threshold retained
a false label on a 64-tone Contestia recording. At 0.90 some weaker
CW detections disappeared. None of these observations guarantee reception
of unstable carriers, arbitrarily short calls or a changing keyer phase.

For noisy gaps the browser also weights phase by amplitude. It requires
the same effective occupancy, at least half the local 1 kHz energy
within ±40 Hz, and separate timing confirmation. Relaxing occupancy
on this path produced a false Morse annotation on the independent
Contestia 1000/32 recording.

When a louder sound outside the central 500 Hz defeats that test,
the browser can combine adjacent blocks with weights 1, 2, 1. It
requires over 75 percent of the 500 Hz energy within ±40 Hz and
over 55 percent of that within ±5 Hz. The mean phase rotation must
stay below 0.15 radians per hop in magnitude. This distinguished the
carrier at 700 Hz from a keying sidelobe near 694 Hz. Smoothing
raises apparent occupancy. A minimum of 20 effective blocks out of
62 admitted a false Morse label on Olivia 32/1000. Requiring more
than half retained the short microphone exercises and rejected that
case. All tentative routes share two slots. A regular group of marks
with short gaps can confirm keying whether or not it contains a dot.

When a tentative peak lies 12 to 30 Hz from a Morse station that just
produced text, require another proposal within three FFT bins in a
different observation, up to four hops later. Overlapping filters can
otherwise copy one signal twice. The two-second audio replay covers
the wait. A very short second station this close to ongoing traffic
may be missed. Isolated calls have no such requirement.

A short call can occupy too little of that window. In particular a 60 WPM
dot lasts only 20 ms. A second route measures the average phase rotation
within marks using at least two adjacent pairs of strong blocks. The pairs
can come from different marks. This refines the carrier without assuming
that the keyer maintains oscillator phase through silence. It also prevents
some keying sidelobes from starting duplicate decoders.

The short route checks frequency concentration and requires mean audio
power during marks to exceed 1.8 times the mean in internal gaps. Silence
before or after the transmission does not count. An Olivia tone can sound
like a dot in isolation while the transmitter keeps sending on other
frequencies. Conversely, another station can fill a real gap and prevent
short-call discovery. Two tentative short tracks share the existing
decoder budget. They need corroborating mark and gap timing before text
is displayed. This can release a single mixed letter, such as `A` or `K`,
without accepting every isolated beep. See the
[cold-start checks](validation.md#automatic-morse-timing-19-december-2026).

A separate controllable mixture combines the actual 20 WPM transmitter
sending `WEAK SIGNAL 73` at 1500 Hz with an independent 35 WPM timing fixture
sending `SOS TEST 73` at a higher carrier. Each source is normalized to unit
peak before applying amplitude 0.5 to the fast station and either 0.5 or
0.25 to the slow station. In the initial test their first marks were aligned, retaining a common
1096-sample lead. The receivers know only their selected carrier. The initial investigation used the original short-window detector and no added noise.

| Carrier spacing | Equal peak amplitudes | Slow station 6 dB weaker |
| --- | --- | --- |
| 95 Hz | Neither complete message recovered | Fast message exact, slow message failed |
| 200 Hz | Both messages exact | Fast message exact, slow message failed |
| 350 Hz | Both messages exact | Both messages exact |

With the original detector, a slower source beginning 0.7 seconds after
the faster source could lose its initial timing even at 350 Hz spacing.

The [finite-window calculation](../_ref/decoder-Morse_code/Astra-6.3/12-window-selectivity.md)
quantifies the selectivity and noise-correlation trade-off. A 20 ms coherent
window improved some literal recording fragments but introduced noise-only
output or slow-start errors. Raising its noise ratio and ignoring short
startup pulses did not retain all existing checks. A faster peak decay also
corrupted a previously recovered Q into Z. Those variants were rejected.

Further bounded comparisons used four farther noise bins, correctly
normalized robust order statistics and a 100 ms noise estimate. An aligned
20 ms admission window with 10 ms edge measurements recovered both messages
in one delayed-onset 200/350 Hz geometry, where the original detector missed
the slower station. It also lost previously recovered primary-station fields
in the independent recording. Taking the lower median avoided two strong
reference-bin outliers and restored the recording's partial checks, while
again failing the delayed 200 Hz source. An original-length-window variant
with robust reference powers and reacquisition after a large power increase
also retained controls but failed to remove spurious initial text and changed
the recording's Q into Z. Those trials were rejected.

### Selective reception with a nearby station

The selected detector combines three consecutive complex Hann measurements
with weights 1/4, 1/2 and 1/4 after rotating them to the middle timestamp.
Combining powers instead would lose the cancellation. This filter places
a double zero at 100 Hz offset. The [calculation](../_ref/decoder-Morse_code/Astra-6.3/12-window-selectivity.md)
gives about 49.46 dB of rejection at 95 Hz for a steady complex sinusoid.
A keyed neighbor still leaks during transitions. The filter is also less
selective at 150 Hz than a single 20 ms Hann window.

The receiver measures background with the middle two of six reference
powers at offsets of ±250, ±350 and ±450 Hz. An asymmetric, energetic
neighbor at ±100 Hz engages the selective measurement for half a second
after the last trigger. A decaying neighbor peak raises the initial gate
to reject keying edges before timing locks. Elsewhere the original 10 ms
edge measurements preserve short marks. A selective carrier observation
opens the timing gate for 1.2 seconds, including ordinary word gaps. These
empirical settings balance weak marks, neighboring traffic and noise.
At Normal squelch the adjacent-energy condition alone requires center
power above 10% of the recent neighbor peak during acquisition and 4.8%
after lock. Other gates still apply. These ratios describe the detector
outputs, not a link budget or an input S/N guarantee.

The expanded native regression uses 95, 200 and 350 Hz spacing, equal
peaks or a 6 dB weaker slow station, aligned starts or a 0.7 second later
slow start, plus Gaussian noise with standard deviation 0.001 and seed 571.
Both messages were exact in all 12 mixtures. A single 20 ms path used
everywhere and a noise floor applied directly to every short edge both
lost required fragments of the recorded exchange. The selected detector
retains those fragments. Unchecked characters still vary by detector and
carrier, including apparent errors around 1512 and 2908 Hz.

A separate check put the fast station **below** the 1500 Hz slow station,
changed slow text to `CQ DX K1ABC 73`, and delayed it by 137, 2777 or 5600
samples beyond aligned starts. With both gain settings, Gaussian noise
of standard deviation 0.002 and seed 61003 plus the delay in samples,
the number of pairs with both messages exact was as follows.

| Spacing, Hz | Original detector | Selective detector |
| ---: | ---: | ---: |
| 70 | 0/6 | 0/6 |
| 90 | 0/6 | 6/6 |
| 110 | 0/6 | 6/6 |
| 135 | 0/6 | 6/6 |
| 200 | 1/6 | 4/6 |
| 350 | 2/6 | 6/6 |

At 70 Hz the number of individual exact messages dropped from five to
one. At 200 Hz two fast messages still failed. These are tuned tests.
The browser must also find each carrier without operator guidance.

On 24 twelve-second white-noise cases at Normal squelch the original
detector emitted 111 characters in 19 cases. The selective detector
emitted none. These development cases used standard deviation 0.014,
seeds 1307+i and carrier 1304+19i Hz for i from 0 through 23. A separate
32-case check at 0.03, seeds 4541+i and 600+73i Hz produced 154 characters
in 24 cases before the change and none after. The deterministic generator
was GCC 14 libstdc++ `mt19937` with `normal_distribution<float>`.
A single-station control sent `CQ TEST 73` at 1500 Hz with noise of standard
deviation 0.1 and seeds 801–808. Both receivers missed exact copy in all
cases with waveform multipliers 0.01, 0.02, 0.05 and 0.1. At 0.2, exact
copy went from seven of eight to eight of eight. None of these counts
establish general sensitivity or a field false-alarm probability.

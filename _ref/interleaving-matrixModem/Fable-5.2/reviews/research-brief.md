# Research brief: interruption tolerance and interleaving for Matrix Modem FSK

26 December 2026 · brief given to every evidence reviewer of this pass ·
research only: no modem code, interface or planner value is changed

This brief states the question, the modem facts a reviewer needs, and the
rules every review follows. Each reviewer also receives a scope of its own
with a ranked list of items to find.

## The question

The user's request, 26 December 2026, in their words:

> Recent Matrix Modem FSK experiments, particularly satellite experiments,
> have demonstrated inadequate interleaving, and implementation changes do
> not seem to have applied so much as minimally needed interleaving broadly
> to so much as most situations.
>
> A sustained interruption could happen across most of a message due to a
> user walking outdoors from indoors, a satellite climbing over obstructing
> terrain. An interruption could repeatedly obstruct much of many 10bit
> intervals due to repeated fading, such as due to satellite tumbling, or
> atmospheric turbulence interacting with vegetation, or walking through a
> forested area.
>
> The explanations are unpredictable, but the important point is that a
> quiet frequency not used for transmissions other than Matrix Modem FSK
> does not by itself assure against particularly severe interruptions.
>
> Preferably, the operator should be able to choose a margin in decibels,
> and interleaving should do the remainder to ensure that no matter how
> some decibels are attenuated or otherwise lost, the message gets through
> as long as the overall signal is not lost more than the margin set in
> decibels allowed for. If there was 3dB margins beyond the SNR otherwise
> achieve, preferably, losing any half of the message should still be
> enough for reception.
>
> At the very least, very nearly the margin expressed in decibels should be
> achieved in interruption tolerance.
>
> In particular, I am very concerned that the interleaving structure chosen
> is not adequate to maximize tolerance for interruption and maximize
> computational ceiling.
>
> There is no situation in which less than complete interruption tolerance
> across a transmitted message is acceptable rather than at best a terrible
> necessary extremely unfortunate compromise.

The user asked that the work begin with "a very serious, very extensive,
comprehensive understanding of the very chaotic, complex, natural
phenomenon and corresponding situations from moderate through worst case",
that it report what the academic literature supports and what
implementations are possible, and that implementations not be overstated:
better ones may still be found.

So the pass has two halves. The first is the phenomenon: how, how deeply,
for how long and how often a narrowband radio signal is interrupted or
attenuated on the paths this modem uses, from moderate to worst case. The
second is what coding and interleaving theory and fielded practice say
about tolerating such losses, and what that costs the receiver in
computation and memory.

## The modem, as far as a reviewer needs it

- **Waveform.** Matrix Modem FSK sends one tone at a time (M-ary FSK on a
  grid of tone positions), at constant amplitude. The receiver measures
  per-tone energy (noncoherent detection) and has coherent branches where
  the path allows. It is a weak-signal modem: an individual tone is often
  far below the noise in its own bin, and only the sum over a whole word
  is detectable.
- **Words.** A message is a train of ten-bit words. Each word is coded
  independently: ten bits give 32 eight-bit labels (256 keyed XOR
  equations), each label is sent `L` times ("copies"), and each of the
  `32L` tones selects one keyed position. The receiver scores all 1,024
  candidate words against all the tone evidence of that word.
- **Durations.** A tone lasts from 16 ms (62.5 baud) to 1.28 s at
  satellite and HF rates, and up to thousands of seconds below 9 kHz. A
  word lasts from about 5 s to 20 s, 123 s (the 26 December 2026 RS-44
  test), 1,024 s, and on extreme HF paths hours to days for a single
  word. A message is typically 1 to about 130 words.
- **One way, no framing.** There is no feedback, acknowledgement or
  repeat request. There are no headers, length fields, preambles or end
  markers: the transmission is ciphertext only. Both ends are configured
  in advance with the same public geometry and key. The receiver finds the
  signal blind (timing, frequency, drift) and closes a message only on
  scored physical quiet in whole word slots after the data.
- **Interleaving today.** Inside a word the copies are spread in rounds
  over the word. Across words, fixed-frequency coded-MFSK profiles stripe
  tones across at most seven adjacent words (a public history budget of
  35,840 search rows or 1,024 s limits the group). A single word, a
  frequency-hopping profile and the long-hold profiles have no cross-word
  interleaving. There is no code across the words of a message: a lost
  word leaves the message incomplete, and on 26 December 2026 a receiver
  that joined after the first word rendered `bdpi` for `ab3pi`.
- **Margin.** The planner sizes a waveform for a required signal-to-noise
  density plus an operator-chosen reserve in decibels (13 dB is a common
  satellite default).
- **Paths and stations.** Below 9 kHz, LF, MF and HF skywave and ground
  wave, VHF and UHF including low-orbit amateur satellites with linear
  transponders (145 and 435 MHz), Earth-Moon-Earth and troposcatter.
  Stations are fixed, portable, handheld, pedestrian and indoor, mostly
  with omnidirectional antennas.
- **Computation.** The project's first design objective for the receiver
  is its computational ceiling: complete real-time service on hard cases
  on CPUs and GPUs (FFT, Tensor Core matrix products), with bounded
  memory. A structure that multiplies blind-search hypotheses or history
  memory has a real cost and must be reported with it.

## What every review must do

1. **Write exactly one file**, the review named in your scope, under
   `_ref/interleaving-matrixModem/Fable-5.2/reviews/`. If you need
   arithmetic, write one standard-library Python 3 script (run it with
   `python3 -I`) at `reviews/scripts/<your-review-name>.py` and save its
   output beside it as `<your-review-name>.out.txt`. Create no other
   files and edit nothing else in the repository. Do not commit.
2. **Begin with the phenomenon or the theorem, not with the modem.**
   Report what the source measured, proved or specified, with its
   conditions: frequency, elevation, environment, speed, sample size,
   year, and what was not covered. Only then say what it implies here,
   and label that as your inference.
3. **Label every figure** with one of: `[measured]`, `[derived]` (your
   arithmetic or the source's from stated inputs), `[modelled]`,
   `[standard]` (a Recommendation or specification), `[documentation]`,
   `[operator report]`, `[proven]`, `[bound]`, `[simulated]`,
   `[review inference]`. Say when a figure is second-hand, from an
   abstract only, or read from a plot.
4. **State frequency and geometry limits.** Most blockage and vegetation
   measurements are at 800 MHz and above. A figure scaled to 145 MHz,
   435 MHz or HF is `[derived]` or `[review inference]`, with the scaling
   law and its source.
5. **Give time structure, not only depth.** For every impairment report,
   where the source allows: depth in decibels, duration of a loss,
   duration between losses, the distribution of both (not only the mean),
   the fraction of time lost, periodicity, and how these change from
   moderate to worst case. A design for interruption needs durations.
6. **Search budget.** About 14 web searches for the whole review. Search
   first for the items ranked highest in your scope. Prefer fetching a
   known address (ITU-R Recommendations at itu.int, arXiv, NASA NTRS,
   DTIC, IPN Progress Reports, publisher abstract pages) over a new
   search. Other reviewers share the same search allowance.
7. **Citations.** Give authors, title, venue, year, and a link. Record a
   DOI only if you saw it on the source or on a registry page; never
   build a DOI from a pattern. For every source say how you read it:
   `opened`, `abstract only`, `second-hand` (name the citing source), or
   `not opened`. Quote sparingly and exactly.
8. **End the review** with four sections: "What this review does not
   establish"; "Searches not run"; "Sources named but not opened"; and
   "Contradictions and doubts" (between sources, and between a source and
   this brief).
9. **Number the sections** (`## 1`, `### 1.1`) so that later notes can
   cite them. Write plainly: full sentences, defined terms, no shorthand
   a newcomer could not follow. Length as needed, typically 30 to 70 kB.
10. **Do not design the modem.** Possible implementations are written
    later from all reviews together. A review may list what its evidence
    favours or rules out, labelled as inference, with the conditions.

## What not to do

- Do not present a model's output, a standard's planning value or one
  operator's account as a measured distribution.
- Do not report a mean fade duration without the distribution or the
  conditions when the source gives them.
- Do not claim that something has not been measured because one search
  did not find it. Say that the search did not find it.
- Do not run or modify the modem, its tests or its build.

## Note added after the reviews

26 December 2026. The repository review found five statements in this
brief that are imprecise or wrong (order inside a word, the width limit,
when the receivers joined on 26 December, spreading inside long holds, and
the planner's default margin). The brief is kept as the reviewers received
it. The corrections are listed in
[`synthesis-brief.md`](synthesis-brief.md#corrections-to-the-research-brief)
and in section 11 of
[`review-repository-interleaving-and-field-evidence.md`](review-repository-interleaving-and-field-evidence.md).

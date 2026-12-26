# Coded noncoherent M-ary FSK when part of the transmission is lost: capacity, combining and side information

26 December 2026 · evidence review for the interleaving research pass of
`_ref/interleaving-matrixModem/Fable-5.2/` · research only: no modem code,
interface or planner value is changed · written to
[research-brief.md](research-brief.md)

Arithmetic for this review:
[scripts/review-noncoherent-mfsk-partial-loss-and-combining.py](scripts/review-noncoherent-mfsk-partial-loss-and-combining.py)
(standard-library Python 3, run with `python3 -I`, about one minute), output in
[scripts/review-noncoherent-mfsk-partial-loss-and-combining.out.txt](scripts/review-noncoherent-mfsk-partial-loss-and-combining.out.txt).
Every number taken from that output is labelled `[derived]` or `[simulated]`
and is theoretical: it follows from the stated textbook model, not from the
modem and not from a measurement.

## 1 Scope, terms and how to read this review

### 1.1 The question

A receiver adds up the energies of many repeated, coded tones. Each tone is
detected without knowledge of its carrier phase and is often weaker than the
noise in its own frequency bin. Part of the tones is lost or attenuated in a
pattern the receiver does not know. This review collects what the literature
on coded noncoherent M-ary frequency-shift keying proves, bounds, simulates or
measures about four things:

- (a) what the loss of a fraction of the symbols costs in decibels, with and
  without knowledge of which symbols were lost;
- (b) which rules for combining the symbols are robust when that knowledge is
  missing;
- (c) how large the noncoherent combining loss is when each tone is weak;
- (d) how a faded tone can be told from a transmission that has ended.

General coding and information theory (block-fading capacity, erasure-channel
capacity, fountain codes) belongs to another review and is touched here only
where a noncoherent result depends on it.

### 1.2 Terms

- **Noncoherent (square-law) detection.** The receiver uses only the energy
  `y = |r|^2` of each matched-filter or FFT-bin output `r`, not its phase.
- **Per-tone signal-to-noise ratio `s`.** Tone energy divided by the noise
  power spectral density, `Es/N0`; equivalently signal power over the noise
  power in a bin as wide as the reciprocal of the tone length.
- **Combining, diversity, integration.** Adding the energies of `N` (or `L`)
  separate transmissions of the same information. The communication
  literature says "diversity of order `L`" or "`L` hops per bit"; the radar
  literature says "noncoherent integration of `N` pulses". They are the same
  operation.
- **Noncoherent combining loss.** The extra total signal energy needed when
  the energy is split over `N` separately detected pieces instead of being
  detected in one piece.
- **Side information.** Knowledge, per symbol or per block, of the channel
  state: in the jamming literature, whether a symbol was hit by interference
  ("jammer state information"); here, whether a tone was lost.
- **Partial-band interference.** Noise of fixed total power concentrated in a
  fraction `rho` of the hopping band, so that a fraction `rho` of the hops
  meets noise raised by `1/rho`. **Pulsed interference** is the same thing in
  time.
- **Cutoff rate `R0`.** A rate below capacity that older work used as the
  practical limit of sequential decoding; it is also the exponent behind
  Chernoff and union bounds on coded error probability.
- **Erasure.** A symbol the decoder is told to ignore. A bounded-distance
  decoder for a code of minimum distance `d` succeeds when
  `2 x (errors) + (erasures) <= d - 1` `[proven]` (textbook; stated for the
  (63,12) Reed-Solomon code by the source of section 7.3).

### 1.3 Reading status and how sources are reported

The two central papers of the ranked list, Stark's 1985 Parts I and II, and
most of the combining-rule papers (Keller and Pursley; Lee, French, Miller and
co-authors; Viterbi 1982; Baum and Pursley) are behind a publisher's paywall.
They were read **as abstracts only** (abstract text as indexed by OpenAlex;
bibliographic data from the Crossref registry or the OpenAlex record). Their
numerical tables were not seen. Eight sources were opened and read in full or
in the relevant parts: Levitt's 1985 JPL report (which restates the
Viterbi-Jacobs and Handbook results), Bar-David and Butman 1973, Richards's
2010 memorandum, a MathWorks documentation page, two JPL progress reports on
tone signalling, a 1997 Naval Postgraduate School thesis, and Franke and
Taylor 2016. Section 10 lists every source with its status.

Statements taken from sources are **paraphrased**, with numbers as printed in
the source; one short phrase is quoted, in section 15.1. Where the paywalled
papers' numbers would have been used, this review computes the corresponding
quantity for the signal-loss case from the standard model and labels it
`[derived]` or `[simulated]`.

## 2 The models of the literature and how they differ from signal loss

### 2.1 The detection statistic (theorem)

Bar-David and Butman (1973, opened) write the noncoherent M-ary FSK channel in
the form used by all later work: in each interval one of `M` orthogonal
signals arrives with unknown, uniformly distributed phase in white Gaussian
noise; the optimum receiver forms `M` envelope statistics; the envelope of the
bin holding the signal is Rician with parameter `alpha^2 = 2 S T / N0`, and
the other bins are Rayleigh `[proven]` (their channel model). In terms of the
energy `y = |r|^2` with unit noise power per bin, a noise-only bin is
exponentially distributed with mean 1, and a signal bin has mean `1 + s` and
variance `1 + 2s`.

Two standard consequences are used throughout.

1. The sum of `N` such energies is a noncentral chi-square variable with `2N`
   degrees of freedom whose noncentrality parameter is the **total** signal
   energy in the `N` bins `[proven]` (standard property; Satorius and others
   2003, opened, use this form for sums of averaged spectra).
2. Therefore the distribution of a plain energy sum does not depend on how
   the signal energy is divided among the `N` bins. Section 4.4 turns this
   into the central `[derived]` result of this review.

### 2.2 Partial-band and pulsed interference

The literature's adversary has a fixed average noise power and chooses the
fraction `rho` of hops (or of time) on which to concentrate it. A hit symbol
sees noise density `NJ / rho`; an unhit symbol sees little or no noise.
Levitt (1985, opened, section I) summarises the history. Houston showed that
an optimised partial-band duty factor turns the uncoded bit error rate from an
exponential into an inverse-linear function of the signal-to-noise ratio
`[bound]`, second-hand through Levitt. Viterbi and Jacobs showed that most of
that advantage is recovered, and the exponential law restored, by optimised
time diversity, which is plain repetition `[bound]`, second-hand through
Levitt. Viterbi's 1982 abstract states the same starting point.

### 2.3 What is different when the signal, not the noise, changes

`[review inference]` In the interference model a hit symbol is **worse than
useless** to a receiver that does not know it was hit: its large noise energy
enters a plain sum and can outweigh many clean symbols. That is why the
literature of section 6 is a literature of clipping, normalising and erasing.
In the signal-loss model a lost symbol is **merely useless**: it adds ordinary
noise and nothing else. Three things follow and are quantified later.

- A plain energy sum cannot fail catastrophically under signal loss. It
  degrades by exactly the energy lost (section 4.4).
- Erasing the bad symbols removes only ordinary noise. Its benefit is the
  removal of a combining loss (section 4.5), not of a catastrophe.
- Side information is cheap to obtain against strong interference (the hit
  symbol is conspicuously loud) and expensive to obtain against signal loss
  when each tone is below the noise (a lost tone looks like every other tone;
  section 7.4).

## 3 Capacity of noncoherent M-ary FSK without loss, and the optimum repetition

### 3.1 Bar-David and Butman 1973 (opened)

"Performance of Coded, Noncoherent, Hard-Decision MFSK Systems", JPL Technical
Report 32-1526, Vol. XIII, pp. 82-91. The paper computes capacity and
sequential-decoding cutoff rate of the M-ary symmetric channel that results
when the receiver picks the largest of `M` envelope outputs, as functions of
the predetection ratio `ST/N0`. Conditions: white Gaussian noise, no fading,
phase independent from symbol to symbol, hard decisions.

- For each predetection ratio there is an optimum number of frequencies. It
  falls as the ratio falls but never goes below 7, so binary FSK is at least
  2.2 dB worse than 7 signals `[derived]` by the source.
- Below `ST/N0 = 1.0` about 8 signals are best, and 2 or 4 signals are worse
  than 8 at every ratio `[derived]` by the source.
- With the predetection ratio bounded, uncoded noncoherent signalling cannot
  reach arbitrarily low error rates; a code over the M-ary channel is needed.
- As `M` grows without limit, the normalised capacity is zero when the
  signal-to-noise ratio per input bit is below `ln 2` `[proven]` in the
  source.

Not covered: soft decisions (announced as under way), fading, any loss.

### 3.2 Butman, Bar-David, Levitt, Lyon and Klass 1976 (abstract only)

"Design Criteria for Noncoherent Gaussian Channels with MFSK Signaling and
Coding", IEEE Trans. Communications 24(10), 1078-1088. The abstract says that
capacity and cutoff rate are computed for hard-decision, unquantized and
quantized receivers as functions of `ST/N0` and of `M = 2TW`, and that the
result relates power, bandwidth, coherence time and noise density to the best
choice of signal duration `T`, bounded by the coherence time `Tc`, and of
`M`. The curves were not seen. The design statement that matters here is in
the abstract: the tone length is bounded by the coherence time, so the
predetection ratio is then a property of the channel, not a free choice.

### 3.3 Stark on fading (abstract and search snippet)

Stark, "Capacity and Cutoff Rate of Noncoherent FSK with Nonselective Rician
Fading", IEEE Trans. Communications 33(11), 1985 (abstract only): capacity and
cutoff rate for hard decisions and for soft decisions with maximum-likelihood
and with square-law combining, and code rates that minimise the required
signal-to-noise ratio. An earlier conference paper (National
Telecommunications Conference 1981; seen only as a search-result snippet of
its ADS record) is reported to state that for both partial-band interference
and fading there is an optimum nonzero code rate, and that for low enough code
rates uniform interference is the interferer's best choice. Both second-hand.

### 3.4 Valenti and Cheng 2005; Guillen i Fabregas and Grant 2007 (abstracts)

Valenti and Cheng (IEEE JSAC 23(9)): turbo-coded, bit-interleaved M-ary
orthogonal modulation, iteratively demodulated and decoded without a phase
reference; the demodulator works with or without fading-amplitude estimates;
results are compared with capacities computed by Monte Carlo; iterative
reception gains up to 1 dB over the non-iterative receiver `[simulated]`,
abstract only. Guillen i Fabregas and Grant (IEEE Trans. Wireless
Communications 6(11)): code design by curve fitting, and decoder metrics that
need no knowledge of the signal-to-noise ratio yet perform well, abstract
only. A search summary of that paper reports earlier turbo-code simulations
within about 0.9 dB of capacity for 4-ary and 1.7 dB for 64-ary noncoherent
FSK in Rayleigh fading `[simulated]`, second-hand through a search summary,
not verified. The capacity tables of both papers were not seen.

### 3.5 Capacity computed for this review

Because the published tables could not be opened, script Part D computes the
capacity of the same textbook channel by Monte Carlo (20,000 samples per
point, common noise across signal-to-noise ratios, equiprobable tones, white
Gaussian noise, no fading, receiver knows `s`).

| M | minimum Eb/N0 | at Es/N0 | capacity there | fraction of log2 M |
|---|---|---|---|---|
| 2 | 6.6 dB | 3 dB | 0.44 bit/symbol | 0.44 |
| 4 | 4.2 dB | 4 dB | 0.96 bit/symbol | 0.48 |
| 16 | 2.1 dB | 5 dB | 1.95 bit/symbol | 0.49 |
| 64 | 1.1 dB | 6 dB | 3.08 bit/symbol | 0.51 |
| 256 | 0.6 dB | 7 dB | 4.41 bit/symbol | 0.55 |

All `[simulated]`, grid step 1 dB, statistical error about 0.1 dB. They agree
in kind with the abstracts above: there is an optimum, nonzero code rate near
one half; larger alphabets need less energy per bit; the optimum symbol is
several decibels **above** the noise.

Below the optimum the capacity falls as the **square** of the per-tone ratio:
`C = (1 - 1/M) s^2 / (2 ln 2)` bits per symbol for `s` well below 1
`[derived]` (second-order expansion; the Monte Carlo values approach it from
below, 0.039 against 0.045 bit at `Es/N0 = -6 dB`, M = 256). The energy per
information bit that capacity requires is then
`Eb/N0 = 2 ln 2 / ((1 - 1/M) s)`, which rises without limit as the tones
weaken `[derived]`:

| per-tone Es/N0 | Eb/N0 needed, M = 2 | M = 16 | M = 256 | excess over the M = 256 optimum |
|---|---|---|---|---|
| -6 dB | 10.4 dB | 7.7 dB | 7.4 dB | 6.9 dB |
| -10 dB | 14.4 dB | 11.7 dB | 11.4 dB | 10.9 dB |
| -15 dB | 19.4 dB | 16.7 dB | 16.4 dB | 15.9 dB |
| -20 dB | 24.4 dB | 21.7 dB | 21.4 dB | 20.9 dB |

(The -6 dB row slightly understates the requirement.)

`[review inference]` A noncoherent system has no "spread the energy as thinly
as you like" limit of the kind a coherent system has. Every halving of the
per-tone ratio below about 0 dB costs about 3 dB of energy per bit. The
literature's design rule (3.2) is to make each tone as long as the channel's
coherence allows and only then to repeat. Where the path forces tones far
below the noise, that penalty is the price of the path's coherence time; it is
the combining loss of section 4 seen at the level of capacity. It also fixes
the regime in which the results below must be read: the modem of the brief
works in the small-signal, square-law regime.

## 4 The noncoherent combining loss at low per-tone ratio

### 4.1 Radar integration (Richards 2010, opened; MathWorks page, opened)

M. A. Richards, "Noncoherent Integration Gain, and its Approximation",
technical memorandum, 9 June 2010 (10 pages, read in full from a copy on a
vendor forum). Noncoherent integration gain is defined as the ratio of the
single-sample ratio needed with one sample to that needed with `N` samples at
the same detection and false-alarm probabilities, and written `N^alpha`.

- Coherent integration gives `alpha = 1` `[proven]`. For noncoherent
  integration `alpha` lies between 0.5 and 1. Example read from a detection
  plot: `N = 10`, detection probability 0.8, false-alarm probability 1e-8,
  gain 8.3 dB, `alpha = 0.833` `[derived]` by the source.
- Noncoherent integration is more efficient when the single-sample ratio is
  high: `alpha` is near 0.9 there, and approaches 0.5 (gain `sqrt(N)`) when
  the single-sample ratio is very low `[derived]`. The memorandum's example at
  -30 dB gives `alpha` about 0.57 and `N` about 36 million, with its own
  warning that Albersheim's equation is then far outside its guaranteed range.
- Albersheim's equation (the memorandum's equation 12), nonfluctuating signal,
  linear detector:
  `SNR_dB = -5 log10 N + (6.2 + 4.54 / sqrt(N + 0.44)) log10(A + 0.12 A B + 1.7 B)`,
  `A = ln(0.62 / Pfa)`, `B = ln(Pd / (1 - Pd))`. Albersheim's abstract (Proc.
  IEEE 69(7), 839, 1981, abstract only) claims accuracy within 0.2 dB over a
  wide range; a search result gives the range as `Pd` 0.1 to 0.9, `Pfa` 1e-7
  to 1e-3, `N` 1 to 8096 (second-hand). Square-law and linear detectors
  differ by about 0.2 dB (Richards, citing Peebles).

Richards's `alpha` is the **overall** exponent `log(gain) / log(N)` counted
from `N = 1`. The script reports the **local** exponent (the slope between
neighbouring `N`). The two are consistent: the local slope reaches 0.5 long
before the overall exponent does.

The MathWorks page "Introduction to Pulse Integration and Fluctuation Loss in
Radar" (opened through a page summariser) gives the noncoherent gain as
between `N^0.6` and `N^0.8` for the usual radar range, citing Barton and
Richards, and calls it insensitive to the two probabilities
`[documentation]`.

### 4.2 The same loss in the communication literature

- Levitt (1985, opened): the linear sum of chip energies is suboptimum and
  produces a noncoherent combining loss when the diversity `L` is large.
- Lee, French and Miller (1984, Part I, abstract only): for square-law linear
  combining without side information under worst-case partial-band noise,
  more hops per bit gave higher error probabilities because of combining
  losses.
- Viterbi (1982, abstract only): time diversity thwarts the interferer at a
  cost he attributes to coherence loss.
- Gulliver and Felstead (1993, abstract only) call the combining loss a
  misconception; section 15.1 resolves the disagreement.

### 4.3 Deep-space tone detection as practice

Sue, Peng and Wyatt (1997, opened), TDA Progress Report 42-130. The Deep Space
One beacon experiment signals one of four messages by one of four subcarrier
tone pairs (20, 25, 30 and 35 kHz). Design goal: detection at a total
power-to-noise-density ratio of 0 dB-Hz in a 1000-second observation
`[documentation]`. The detector takes 1000 one-second FFTs (the coherent time
is limited by oscillator instability; maximum drift 0.05 Hz/s, initial
uncertainty 2 kHz) and sums the 1000 power spectra after alignment to a set of
drift hypotheses `[documentation]`. Simulations and experiments with recorded
Galileo spare-transponder oscillator data put the detection loss, including
the alignment loss, at about 1 dB for a 50-second average and below 2 dB for
1000 seconds (`[simulated]` and `[measured]` on oscillator data, as the
source describes it; the source does not say against which reference the
loss is counted, and it should not be read as the combining loss of 4.4).
Noncoherent tone pairs need about 0 dB-Hz where coherent BPSK with a
carrier loop at its practical limit of 2 Hz needs 15 dB-Hz `[modelled]`.
Conditions: deep-space downlink, no fading, slow drift; nothing is said about
interruption.

The Mars Exploration Rover entry tones (8.3) are the second example: each 10 s
tone is detected from an average of `M = T x delta-f = 100` magnitude-squared
FFTs at 10 Hz resolution `[documentation]`.

### 4.4 The loss computed exactly, and the pattern-independence result

Script Part A evaluates the exact probability that a plain sum of `N`
noise-only energies exceeds a plain sum of `N` energies containing total
signal energy `gamma` (the pairwise error between the transmitted candidate
and an unrelated one). Two exact formulas, one derived for this review and the
textbook closed form for `L`-fold square-law combining of binary orthogonal
signals, agree to better than 1e-9 relative for `N` up to 512 `[derived]`.

Total energy `gamma / N0` needed for pairwise error 1e-6 (about a 1e-3 union
bound over 1,023 competitors) `[derived]`:

| tones summed N | total energy needed | per-tone ratio | combining loss against N = 1 | local exponent alpha |
|---|---|---|---|---|
| 1 | 14.2 dB | 14.2 dB | 0.0 dB | - |
| 8 | 16.0 dB | 6.9 dB | 1.8 dB | 0.77 |
| 32 | 17.7 dB | 2.7 dB | 3.5 dB | 0.69 |
| 128 | 19.9 dB | -1.2 dB | 5.7 dB | 0.62 |
| 1,024 | 23.8 dB | -6.4 dB | 9.6 dB | 0.55 |
| 4,096 | 26.6 dB | -9.6 dB | 12.4 dB | 0.53 |
| 65,536 | 32.4 dB | -15.8 dB | 18.2 dB | 0.51 |
| 262,144 | 35.4 dB | -18.8 dB | 21.2 dB | 0.50 |

In the detection formulation (Part B: detection probability 0.9, false-alarm
probability 1e-6) the exact square-law values agree with Albersheim's equation
within 0.35 dB from `N = 1` to `N = 262,144` `[derived]`.

**Pattern independence.** Because the sum is noncentral chi-square with
noncentrality equal to the total signal energy (2.1), the error probability
of plain summation is a function of `N` and of the total received signal
energy only `[proven]` for this model. The script prints the same pairwise
error, 2.198442e-03, for 64 tones at equal strength, for 32 at double strength
with 32 lost, for 16 at fourfold strength with 48 lost, and for one tone
carrying everything with 63 lost `[derived]`. Conditions: unweighted sum;
equal noise power in every bin; lost tones carry noise only; the competitor
shares no tone position with the transmitted candidate; nothing is normalised
by a level estimated from the same tones.

### 4.5 Half the tones lost against all tones 3 dB weaker

From 4.4 and Parts A to C `[derived]`:

- **Loss unknown to the receiver, plain summation.** Losing a fraction `p` of
  the `N` tones of a decision costs exactly `10 log10(1/(1-p))` dB of per-tone
  ratio, at every `N` and every per-tone ratio. Half the tones lost is
  **exactly** equivalent to all tones 3.01 dB weaker.
- **Loss known to the receiver** (only surviving tones are summed). The cost
  is smaller, because `pN` noise-only terms leave the sum:

| N | per-tone ratio, no loss | cost p = 0.25 | p = 0.5 | p = 0.75 | p = 0.875 |
|---|---|---|---|---|---|
| 8 | 6.9 dB | 0.94 dB | 2.31 dB | 4.74 dB | 7.27 dB |
| 32 | 2.7 dB | 0.85 dB | 2.07 dB | 4.27 dB | 6.58 dB |
| 128 | -1.2 dB | 0.77 dB | 1.87 dB | 3.84 dB | 5.91 dB |
| 1,024 | -6.4 dB | 0.69 dB | 1.67 dB | 3.39 dB | 5.17 dB |
| 4,096 | -9.6 dB | 0.66 dB | 1.59 dB | 3.22 dB | 4.88 dB |
| 65,536 | -15.8 dB | 0.63 dB | 1.53 dB | 3.07 dB | 4.62 dB |
| unknown, any N | | 1.25 dB | 3.01 dB | 6.02 dB | 9.03 dB |
| known, small-signal limit `5 log10(1/(1-p))` | | 0.62 dB | 1.51 dB | 3.01 dB | 4.52 dB |

  (Pairwise error 1e-6. At a 1e-3 target the same `N` gives values up to
  0.2 dB lower for `p` up to one half and up to 0.55 dB lower beyond.)
- **The radar name for the difference** between the two rows is the
  *collapsing loss*: the loss from integrating noise-only samples together
  with signal samples, with collapsing ratio `rho = 1/(1-p)`. For `rho = 2`
  Part B gives 0.74 dB at `N = 8`, 1.20 dB at `N = 128`, 1.44 dB at
  `N = 4,096`, 1.49 dB at `N = 65,536`, limit `5 log10(rho) = 1.51 dB`
  `[derived]`. No radar source that defines the term was opened (section 14).
- **In copies rather than decibels.** If the per-tone ratio is fixed and half
  of all tones will be lost, the number of tones summed must grow by a factor
  of 2.8 (`N = 16`) to 3.9 (`N = 16,384`), limit 4, when the loss is unknown,
  and by exactly 2 when it is known `[derived]`. A uniform 3 dB attenuation
  needs the same factor as the unknown loss.
- **Partial attenuation.** If a fraction `p` of the tones is attenuated by
  `A` dB instead of lost, plain summation behaves as a uniform power gain
  equal to the **mean** gain `E[g]` (exact). A receiver that knew the gains
  and weighted each tone in proportion to its gain would behave, in the
  small-signal regime, as a uniform gain equal to the **root mean square**
  gain `sqrt(E[g^2])` `[derived]`. Examples: half the tones 6 dB down costs
  2.04 dB plain and 1.37 dB ideally weighted; three quarters 10 dB down costs
  4.88 dB and 2.95 dB.
- **Fully coherent summation behaves differently.** If the `N` complex
  outputs of a candidate are added in phase, unknown loss costs
  `20 log10(1/(1-p))` dB (6.02 dB for half) and known loss costs
  `10 log10(1/(1-p))` dB (3.01 dB for half), at any per-tone ratio
  `[derived]`. A coherent sum is therefore twice as sensitive, in decibels,
  to an **unknown** loss as a square-law sum, and gains twice as much from
  knowing the pattern.

`[review inference]` The decibel margin of the brief and the tolerable lost
fraction are tied together by these results. Part H `[derived]`:

| margin above the no-loss requirement | fraction of one word's tones that may be lost: unknown positions, plain sum | known positions, N = 320 | known, N = 3,200 | known, small-signal limit |
|---|---|---|---|---|
| 1 dB | 0.21 | 0.33 | 0.35 | 0.37 |
| 3 dB | 0.50 | 0.68 | 0.72 | 0.75 |
| 6 dB | 0.75 | 0.89 | 0.92 | 0.94 |
| 10 dB | 0.90 | 0.97 | 0.98 | 0.99 |
| 13 dB | 0.95 | 0.988 | 0.993 | 0.9975 |

The table holds **per decision**: the loss must fall inside the tones that one
word decision adds up, and every word must lose no more than its share. A loss
that removes a whole word is not covered by any margin (11.5).

## 5 Partial-band and pulsed interference with coding and diversity

### 5.1 Optimum diversity restores the exponential law at a cost of about 3 dB

Levitt (1985, opened; JPL Publication 84-90, also IEEE JSAC 3(5)) analyses
frequency-hopped M-ary FSK with `L`-fold time diversity, a linear sum of
noncoherently detected chip energies and perfect knowledge of which chips were
hit, by Chernoff bounds. Its Table 6 lists the exponential coefficient `delta`
in `BER <= (M/4) exp(-delta Eb/NJ)` for noise interference with optimum
diversity, `K = log2 M`:

| interference | K = 1 | K = 2 | K = 3 | K = 4 | K = 5 |
|---|---|---|---|---|---|
| broadband noise | 0.5000 | 1.0000 | 1.5000 | 2.0000 | 2.5000 |
| worst-case partial-band noise, optimum diversity | 0.2500 | 0.5000 | 0.7500 | 1.0000 | 1.2500 |

`[bound]` (Chernoff, linear combining, perfect side information; Levitt cites
the partial-band row to Viterbi and Jacobs 1975 and to the Handbook). The
partial-band coefficient is exactly half the broadband one: with optimum
repetition the worst-case concentrated interferer costs a factor of two,
3.0 dB, in the exponent `[bound]`. Further statements from the same report:

- The optimum diversity is proportional to `Eb/NJ`. For the one case whose
  formula is printed (binary FSK, one interfering tone per band, exact
  result), `L_opt = e^-1 Eb/NJ` for `Eb/NJ > e`, so each chip at the optimum
  carries `Ec/NJ = e`, 4.3 dB `[derived]` by the source. In that case, at a
  bit error rate of 1e-5 (body text; the figure caption is illegible in the
  scan), optimum diversity improves on `L = 1` by 35 dB and ends 1.6 dB worse
  than broadband noise `[derived]` by the source.
- The minimum is relatively insensitive to small deviations of `L` from the
  optimum.
- With perfect side information an error requires that all `L` chips be hit.

Levitt's companion paper (IEEE JSAC 3(5), 622-626, abstract only) adds a
caution: the published optimum assumes the interferer chooses its fraction
first; with the order of optimisation reversed the conditions and the
performance differ, so the earlier solution is not a saddle point.

### 5.2 Viterbi and Jacobs 1975 (abstract only, and second-hand)

"Advances in Coding and Modulation for Noncoherent Channels Affected by
Fading, Partial Band, and Multiple-Access Interference", Advances in
Communication Systems, Vol. 4, Academic Press, 1975, pp. 279-308. Only an
abstract was seen, through a search summary of the ADS record: the chapter
compares soft and hard decisions, block-orthogonal and dual-k convolutional
codes, modulation formats suited to optimum diversity, and treats the
worst-case distribution of partial-band interference in an appendix. Its
quantitative result is known here only through Levitt (5.1) and through
Crepeau (1990, abstract only), who names it as the non-fading reference.

### 5.3 Omura and Levitt 1982 (abstract only)

"Coded Error Probability Evaluation for Antijam Communication Systems", IEEE
Trans. Communications 30(5), 896-903: a general union-Chernoff bound on coded
bit error probability that separates the code from the rest of the system
(interference, suboptimum detectors, and decoding metrics that do or do not
use knowledge of the interferer's state). This is the method behind the
cutoff-rate comparisons of the Handbook. No number was seen.

### 5.4 Stark 1985, Parts I and II (abstracts only)

Part I, "Capacity and Cutoff Rate", IEEE Trans. Communications 33(10),
1036-1044. Part II, "Coded Performance", 33(10), 1045-1057. From the
abstracts: worst-case partial-band Gaussian interference is assumed; capacity
and cutoff rate are computed against signal-to-noise ratio for soft-decision
and hard-decision receivers, each with and without side information; optimal
code rates are found for each case; the signal-to-noise ratio required for
reliable communication is given as a function of code rate. Part II evaluates
decoded bit error probability for soft decisions with side information and
hard decisions with and without it.

Two further statements are available only second-hand, as search-result
summaries of the record of Stark's 1982 thesis (University of Illinois; the
record page returned an access error): that partial-band interferers can be
neutralised when the code rate is below a constant set by the modulation and
demodulation, and that capacity without side information increases with the
memory length while the cutoff rate decreases.

**Not obtained:** the capacities and cutoff rates themselves, the worst-case
fraction as a function of rate, and the decibel difference between "with" and
"without" side information. No number from Parts I or II appears in this
review.

### 5.5 Channels with block interference (abstracts only)

McEliece and Stark, "Channels with block interference", IEEE Trans.
Information Theory 30(1), 44-53, 1984: the interference state is constant over
blocks of `m` symbols. With everything else fixed, capacity increases with the
memory length while the cutoff rate generally decreases `[proven]`, abstract
only; the authors conjecture that the cutoff rate measures coding delay
rather than complexity. Stark and McEliece, "On the capacity of channels with
block memory", 34(2), 322-324, 1988 (abstract only): in the game between coder
and interferer the optimum coding and noise distributions are independent
from symbol to symbol within a block.

`[review inference]` This pair matters for interleaving. An ideal interleaver
makes the channel look memoryless to the decoder. That raises the cutoff rate
(simple decoders work) and it **lowers** the capacity available without side
information, because the memory was the receiver's only means of learning the
state. The later literature reconciles the two by estimating the state per
time block **before** de-interleaving and passing it to the decoder (6.1, rule R9).

### 5.6 Imperfect side information (Kwon 1990, abstract only)

IEEE JSAC 8(5), 750-761: capacities and cutoff rates of noncoherent FH/MFSK
under partial-band noise with perfect, imperfect and no knowledge of the
interferer's state; the imperfect generators decide from the energy in a
nearby unused tone or from the total energy in the `M` signalling tones. With
hard decisions and high code rates the difference from perfect knowledge can
exceed 1 dB; with soft decisions it is negligible `[derived]` by the source.
Condition: the state is detectable because interference raises the energy of
the whole symbol. That is not the signal-loss case.

### 5.7 Fading changes the worst case (Crepeau 1990, abstract only)

IEEE JSAC 8(5): noncoherent binary FSK in worst-case partial-band Gaussian
interference with Nakagami-m fading. The results bridge the Viterbi-Jacobs
non-fading result and Rayleigh fading, where broadband interference is the
worst case; the worst-case fraction grows with the fading variance; any
fading milder than Rayleigh still calls for a partial-band strategy at high
enough `Eb/NI` `[derived]` by the source.

### 5.8 Pulsed (time-gated) interference with coding and interleaving

No source that treats pulsed interference by name was opened. Levitt (1985)
cites the Handbook of Simon, Omura, Scholtz and Levitt (Volume II, Chapter 2)
for the diversity results above and speaks of time diversity throughout, but
the Handbook itself was not obtained. `[review inference]` The models
coincide once coded symbols are ideally interleaved: a pulsed interferer of
duty factor `rho` then hits each coded symbol independently with probability
`rho`, which is the memoryless model of 5.1 to 5.4. Without interleaving the
pulsed channel is a block-interference channel in the sense of 5.5. This
identification is the reviewer's, not a statement read in a source.

## 6 Combining without side information, rule by rule

### 6.1 The rules and what each needs

Sources in this section were read as abstracts unless marked. The decibel gaps
between rules, which are in the papers' figures, were not seen; the table
records what each rule needs and what each paper concludes, in paraphrase.

| rule | what it does | what it must know | what the source concludes | source, status |
|---|---|---|---|---|
| R1 linear square-law (plain) sum | adds the energies | nothing | no diversity gain under worst-case partial-band noise; more hops per bit made errors more likely; far from optimum under interference | Lee, French, Miller 1984 Part I; Gong 1983; abstracts |
| R2 adaptive gain control | weights each hop by the inverse of its measured noise | measured noise power per hop | diversity gain is realisable when the interference-power reduction outweighs the combining loss | Lee, Miller, Kim 1984 Part II; coded version Lee, French, Miller 1988; abstracts |
| R3 soft limiting, clipped-linear | clips each energy before adding | the signal level (to set the clip) | rejects narrow-band interference well; practical drawback: it depends on measuring the signal output voltage | Keller and Pursley 1987, abstract |
| R4 self-normalising | divides each hop's detector outputs by their sum over the `M` bins | nothing | achieves diversity gain without knowing signal or interference levels; above three hops per bit the worst case becomes broadband interference | Miller, Lee, Kadrichu 1986, abstract; Nikolakopoulos 1997, opened |
| R5 noise-normalised | divides each hop by its measured noise | noise measurement per hop | diversity sharply reduces partial-band degradation in Rician fading whatever the strength of the direct component | Robertson and Ha 1992, abstract |
| R6 ratio statistic | combines per-hop ratios of bin energies | nothing | exact error probabilities compared with optimum combining under perfect side information, clipped-linear, ratio-threshold with majority logic, and self-normalising; judged very good for partial-band interference with Rayleigh fading | Keller and Pursley 1989, abstract |
| R7 ratio-threshold test | one quality bit per symbol from the ratio of the largest to the second-largest filter output | a threshold | coded performance improves by as much as 6 dB against a tone interferer; tone and partial-band interference become nearly as harmless as full-band noise in a coded system; lower redundancy becomes preferable | Viterbi 1982, abstract |
| R8 Bayesian erasure insertion | erases a symbol when a reliability statistic crosses a fixed threshold; no test symbols | statistics of the channel | large coding gains under strong interference, error probabilities lower by several orders of magnitude; compared with the ratio-threshold test and with erasing every hit symbol | Baum and Pursley 1992; Baum 1992 thesis; abstracts |
| R9 iterative estimation in the decoder | estimates the state of each hop or block from decoder feedback | block structure | turbo decoding with channel-state estimates computed iteratively when no side information exists; expectation-maximisation estimates of amplitude and noise density per block | Kang and Stark 1998; Cheng, Valenti, Torrieri 2007; Torrieri, Cheng, Valenti 2008; abstracts |
| R10 product and order-statistic combining | multiplies, or ranks, per-hop outputs | nothing | product combining is named in a registry record (Shen and Su 2002); no statement read | not obtained |

### 6.2 Further observations from abstracts

Three further observations:

- Pursley and Wilkins (1997) compare four ways to obtain side information in
  slow hopping: two send extra symbols, two use soft demodulator outputs; they
  bound the achievable information rate of each for Rayleigh fading,
  partial-band interference and wideband noise.
- Macdonald and Pursley (2003): staggered interleaving of Reed-Solomon code
  words with iterative errors-and-erasures decoding lets unreliable symbols be
  erased without side-information symbols. Park and others (2018): iterative
  erasure insertion needs neither a pre-optimised threshold nor channel-state
  information, and a ratio-based measure is the best of the one-dimensional
  schemes they analyse.
- Cheun and Stark (1991), multiple-access hopping with one binary symbol per
  hop and equal powers: a simple hard-decision receiver does much better than
  one that uses perfect side information to erase the symbols on hit hops.
  Erasure is the right use of side information only when the hit symbol is
  worthless; a symbol that is merely degraded is better weighted than erased.

### 6.3 What transfers to signal loss

`[review inference]`, supported by Parts C, D and G of the script.

1. Rules R2 to R8 exist to stop a **loud** symbol from dominating a sum. A
   lost tone is not loud. Against pure signal loss in white noise they have
   nothing to remove, and the normalising rules (R4, R6, R7) discard
   amplitude information that a weak-signal receiver needs. The
   self-normalising and ratio rules are built from the largest and
   second-largest of `M` bin energies in one symbol, which carry almost no
   information when the tone is below the noise.
2. When the loss is independent from tone to tone and unknown, **no rule can
   do materially better than the plain sum at low per-tone ratio.** Part D
   computes the mutual information of that channel directly: at
   `Es/N0 = -4 dB`, M = 256, the unknown loss of half the symbols costs
   3.04 dB and of three quarters 5.91 dB `[simulated]`, against 3.01 and
   6.02 dB for the plain sum. The optimum per-tone metric
   `ln(p + (1-p) Lambda)` is linear in the likelihood ratio `Lambda` when
   `Lambda` is close to 1.
3. A gain over the plain sum becomes possible only when losses come in
   **blocks** long enough for a block to reveal its own state. Part G
   simulates a word cut into `nb` time blocks of which an unknown half is
   lost, with three rules: plain sum; a soft-limited rule that adds
   `ln(1/2 + 1/2 exp(mu z - mu^2/2))` per block (the likelihood when each
   block is independently lost with probability one half); and a genie that
   knows the lost blocks. Cost in decibels of per-tone ratio at pairwise error
   1e-2 `[simulated]`, 20,000 trials, error about 0.05 dB:

| blocks per word nb | block deflection mu at the genie's operating point | plain sum | soft-limited rule, positions unknown | genie |
|---|---|---|---|---|
| 2 | 3.3 | 3.04 dB | 1.88 dB | 1.53 dB |
| 4 | 2.3 | 3.03 dB | 2.27 dB | 1.53 dB |
| 8 | 1.6 | 3.09 dB | 2.47 dB | 1.45 dB |
| 16 | 1.2 | 3.00 dB | 2.60 dB | 1.49 dB |
| 32 | 0.8 | 3.01 dB | 2.75 dB | 1.45 dB |
| 64 | 0.6 | 3.00 dB | 2.86 dB | 1.48 dB |

   This is the block-interference principle of McEliece and Stark (5.5)
   reproduced for signal loss: the less finely the loss is chopped relative
   to the word, the more of the 1.5 dB gap a receiver can recover without
   being told anything. The rule needs the per-block deflection and the prior
   loss probability, not the positions. It illustrates the principle and is
   not a proposed implementation; the decoder-feedback estimators of rule R9 are
   the literature's stronger form of the same idea, and better rules may
   exist.
4. The robust rules keep their original purpose wherever the channel is
   **not** quiet: a strong unrelated signal, an impulsive burst or a spur
   inside the tone grid is the interference case of this section, and a plain
   sum has no protection against it. The brief's premise of a quiet frequency
   removes this case by assumption; the literature gives no reason to think
   plain summation is safe when the premise fails.

## 7 Reed-Solomon and other coded M-ary FSK with errors and erasures

### 7.1 Pursley and Stark 1985 (abstract only)

"Performance of Reed-Solomon Coded Frequency-Hop Spread-Spectrum
Communications in Partial-Band Interference", IEEE Trans. Communications
33(8), 767-774. Two goals are stated: good performance in partial-band
Gaussian interference through coding and diversity, and complete
neutralisation of narrow-band interference whatever its power or statistics.
Reed-Solomon coding with a parallel errors-and-erasures decoder is reported
to achieve both. A methodological warning follows: the Chernoff bound for
M-ary orthogonal signalling is a very poor approximation in many cases of
interest. That warning applies to the coefficients of 5.1.

### 7.2 Related sources

- Ma and Poole (1984, abstract only): across block and convolutional, binary
  and M-ary codes under worst-case partial-band noise, the best results come
  from M-ary signalling with optimum diversity and M-ary codes (Reed-Solomon,
  dual-k convolutional, orthogonal convolutional, concatenated) `[derived]`
  by the source.
- Matsumoto and Higashi (1992, abstract only), Reed-Solomon coded M-ary FSK
  in a hopping mobile channel: erasing `K` symbols and correcting `C` errors
  gives an equivalent diversity order of `(K+1)(C+1)` `[derived]` by the
  source.
- Nikolakopoulos (1997, opened; Naval Postgraduate School thesis): for the
  self-normalising binary receiver with four hops per bit in Rayleigh and
  Rician fading, hard-decision Reed-Solomon codes of rate near 2/3 were best
  in every case examined `[derived]` by the source. Conditions: fixed
  transmitted power and bit rate, hard decisions; the optimum rate is specific
  to those conditions.

### 7.3 Soft information for a Reed-Solomon coded 64-tone weak-signal mode (Franke and Taylor 2016, opened)

"Open Source Soft-Decision Decoder for the JT65 (63,12) Reed-Solomon Code",
QEX, May/June 2016. JT65 sends 63 data symbols of 64-tone FSK at 2.69 baud in
46.8 s, protected by a (63,12) Reed-Solomon code, for Earth-Moon-Earth and HF
paths `[documentation]`. What the paper reports:

- Erasure accounting: with perfect erasure information up to 51 wrong symbols
  can be corrected, against 25 errors without it `[proven]`.
- Side information is taken per symbol from the fractions of power in the
  largest and second-largest bins (the rank of the largest, and the ratio of
  second to largest). These index an empirical table of erasure probabilities,
  and many random erasure patterns are tried `[documentation]`.
- A **word-level** statistic is added because per-symbol information runs
  out. The per-symbol soft distance identifies the correct word reliably only
  when the per-symbol ratio exceeds about 4 in linear units (6 dB). Weaker
  signals are decoded by using, for each candidate word, the average power in
  the bins that the candidate names, which is the plain energy sum over the
  candidate's tone positions. A word is accepted when the second-best
  candidate's value is a set fraction below the best one's, with the
  threshold chosen by simulation to keep false decodes rare
  `[documentation]`.
- On the white-noise channel the soft-decision decoders are about 2 dB better
  than the hard-decision decoder `[simulated]`, 1,000 transmissions per
  point. The paper's reference point of -24 dB in a 2500 Hz bandwidth equals
  `Eb/N0 = 5.1 dB`, and by the paper's conversion `Es/N0 = 5.7 dB`
  `[derived]`.
- With simulated Rayleigh fading of Doppler spread 0.2 Hz and 1.0 Hz (symbol
  rate about 2.7 Hz), the hard-decision decoder degrades severely and the
  soft decoders much less. At 0.2 Hz the soft decoder's success rate near
  threshold was slightly **higher** than without fading, which the authors
  attribute to signal peaks supplying the needed information at this low code
  rate `[simulated]`.

Not covered: on/off blockage, time structure of losses, per-symbol ratios much
below about 5 dB.

`[review inference]` Two points carry over. First, the last item is the
low-rate noncoherent effect of 4.5 observed in a fielded decoder: at a low
code rate with soft information, energy that arrives concentrated in peaks is
worth at least as much as the same energy spread evenly. Second, the ratio
test that is useless per tone at low per-tone ratio is used with success
**per word**, on the summed statistic, where the ratio is high by design.

### 7.4 What side information is practical when each tone is below the noise

Part E computes how many tones must be pooled before a plain energy test can
tell "signal present" from "signal absent", even when the tone positions are
already known (for example the positions of a decoded word) `[derived]`:

| per-tone ratio | tones for Pfa 1e-2, Pd 0.9 | tones for Pfa 1e-3, Pd 0.99 | tones to decode a word (pairwise 1e-6) | pooled fraction of a word |
|---|---|---|---|---|
| +6 dB | 3 | 7 | 11 | 0.27 to 0.64 |
| 0 dB | 23 | 53 | 83 | 0.28 to 0.64 |
| -6 dB | 251 | 569 | 884 | 0.28 to 0.64 |
| -10 dB | 1,416 | 3,205 | 4,957 | 0.29 to 0.65 |
| -20 dB | 131,342 | 296,180 | 456,400 | 0.29 to 0.65 |

`[review inference]` At every per-tone ratio, a block must contain roughly 0.3
to 0.65 of the tones of a decodable word before its presence can be judged at
these error rates. Per-tone and per-label side information of the kind
assumed in sections 5 and 6 does not exist for a receiver whose tones are
below the noise. Side information exists at the scale of a large part of a
word, and only for tones whose positions a candidate word has already
supplied. Weaker, probabilistic state estimates (as in Part G) need less.

## 8 Long noncoherent integration when the signal comes and goes

### 8.1 Radar: binary integration and fluctuating targets (MathWorks page, opened)

- Binary ("M-of-N") integration thresholds each sample and counts. Its loss
  against optimal noncoherent integration is about 1 to 1.2 dB and is
  insensitive to the probabilities and to `N`; a good choice for a
  nonfluctuating target is `M = 0.955 N^0.8` (attributed to Richards)
  `[documentation]`.
- Fluctuation loss: for a target whose strength is constant during a look and
  changes between looks (Swerling 1), the loss depends little on the number
  of pulses and strongly on the detection probability; for pulse-to-pulse
  fluctuation (Swerling 2) it falls rapidly with `N` `[documentation]`.
- Diversity gain: at detection probability 0.9 with `N = 16`, eight
  independent groups of two pulses need a detectability factor almost 5 dB
  lower than all sixteen pulses integrated coherently `[documentation]`,
  from the page's example.

`[review inference]` These statements belong to per-sample ratios near or
above 0 dB, where a per-sample threshold is meaningful. They do not say what a
count of threshold crossings loses when each sample is far below the noise;
the search did not find that case. The fluctuation statements match 4.5: a
strength that changes within the integration window is averaged by the sum,
and what remains is the loss of mean energy.

### 8.2 Satellite navigation: weak-signal acquisition (abstracts and search results)

Search results on high-sensitivity receivers agree on the mechanism:
noncoherent accumulation removes data-bit signs by squaring, which also
squares the noise (the *squaring loss*), and a longer coherent interval before
squaring reduces it (patent and tutorial snippets, not opened).
Gomez-Casco, Lopez-Salcedo and Seco-Granados (IEEE Trans. Aerospace and
Electronic Systems 56(3), 2020; abstract only) derive Bayesian and
generalised-likelihood noncoherent detectors for reacquiring weak signals
under bit and phase uncertainty and report a clear gain in detection
probability over the conventional detectors `[simulated]`. Borio, O'Driscoll
and Lachapelle (2009, abstract only) give detection and false-alarm
expressions for noncoherent, coherent and differentially coherent combining.
The search did not find a quantitative treatment of **blockage during** a long
noncoherent accumulation.

### 8.3 Deep-space tones under dynamics and fading (Satorius and others 2003, opened)

"Direct-to-Earth Communications and Signal Processing for Mars Exploration
Rover Entry, Descent, and Landing", IPN Progress Report 42-153, 15 May 2003.
Conditions: 8.4 GHz direct-to-Earth link from a low-gain spacecraft antenna;
analysis, simulation and ground tests ahead of the 2004 landings.

- Signal: one of 256 frequencies at a time on a subcarrier, 8 bits every
  10 s, chosen because high dynamics and low signal-to-noise ratio would not
  reliably support phase-coherent communication `[documentation]`.
- Detection: magnitude-squared FFTs over sub-segments are averaged for each
  hypothesised frequency rate; the tone statistic is noncentral chi-square
  with 256 candidates. With 10 Hz resolution and 10 s tones (`M = 100`),
  99 percent tone detectability, the mission goal, needs a total
  power-to-noise-density ratio of about 13 dB-Hz `[derived]` by the source.
  The carrier must be acquired first, which needs 20.5 to 22.5 dB-Hz at an
  acquisition probability of 0.99, depending on the modulation index
  `[derived]` by the source.
- Ground test at low dynamics (1 Hz resolution, `M = 10`): 13 of 1004 tones
  were demodulated wrongly, a tone-error probability of about 0.013 at an
  estimated 11.1 dB-Hz, where theory predicted about 0.00002. The source
  calls this a 2.2 dB implementation loss, due in part to carrier-tracking
  errors and possibly to tone-boundary timing that was not re-synchronised
  `[measured]`, ground test.
- Time structure of the impairments expected (`[documentation]` unless
  marked):
  - a **complete outage** of about 30 s on the earlier Pathfinder mission
    during the period of highest dynamics, cause unknown, possibly plasma
    `[measured]`, second-hand in this source;
  - during bridle descent, about 80 s long, antenna gain toward Earth that is
    low, rapidly varying and poorly predictable; a ratio anywhere from 5 to
    almost 30 dB-Hz as the lander swings and rotates, a range of the order of
    20 dB, with rotation of the order of 2 rpm `[modelled]`;
  - the expectation that detection succeeds at the upper end of that range,
    so that some but not all tones of this phase are detected; the phase
    holds only four to eight distinct signals.
- Counter-measures chosen: for the bridle phase the tone may be lengthened to
  20 s, trading fewer messages for more reliable ones; after an outage the
  recorded signal is reacquired later and tracked **backwards in time** to
  the end of the outage `[documentation]`.

Not covered: any coding across tones; the source accepts the loss of the
tones that fall into the outage.

`[review inference]` This is the closest fielded analogue found: one of 256
tones at a time, each detected from an average of many short spectra, on a
link expected to disappear for tens of seconds and to swing by 20 dB. Its
designers used longer tones against variable strength and non-causal backward
processing against outages, and accepted lost symbols because the format had
no code to recover them.

## 9 Telling a fade from the end of a transmission

### 9.1 What change-detection theory offers (abstracts only)

- Page's cumulative-sum test (Biometrika 41, 1954; registry record only, not
  opened) is the classical detector of a persistent change. Xie, Zou, Xie and
  Veeravalli (IEEE JSAIT 2(2), 2021; abstract only) survey sequential change
  detection and its extensions.
- Guepie, Fillatre and Nikiforov, "Sequential Detection of Transient
  Changes", Sequential Analysis 31(4), 528-547, 2012 (abstract only). The
  change begins at an unknown time and lasts a finite, known duration. A
  detection that comes after the signal has disappeared counts as a miss.
  The criterion is to minimise the worst-case probability of missed detection
  subject to a false-alarm rate over a given period. The proposed test is a
  window-limited cumulative sum, with an upper bound on the worst-case miss
  probability and bounds on the false-alarm rate `[bound]`.
- Sokolov, Spivak and Tartakovsky, "Detecting an intermittent change of
  unknown duration", Sequential Analysis 42(3), 269-302, 2023 (abstract
  only). They argue for controlling the local conditional probability of a
  false alarm, not the average run length, and for maximising the local
  conditional probability of detection; they show that the cumulative sum,
  the window-limited cumulative sum and the finite moving average are
  maximum-likelihood stopping rules for a change of unknown duration.

### 9.2 What this means for a signal that disappears and may return

`[review inference]` The theory treats exactly the two events of interest: a
change that persists (the transmission ended) and a change of finite duration
(a fade, after which the signal returns). It supplies tests and bounds for
each. It does not supply a way to tell them apart **while the signal is
absent**. During a fade that removes the signal the observations are noise;
after the end of a transmission the observations are noise; the two have the
same distribution, and no statistic of those observations can separate them.
They are separated only by what is known beforehand (how long fades last on
the path, set against the timing of the quiet test) and by what comes
afterwards (whether signal returns). The transient-change formulation adds one
usable idea: fix the false-alarm probability over a stated period and bound
the worst-case miss over a window of stated length. That makes the window
length an explicit quantity tied to the longest fade that must be ridden
through.

The lookups run for this section found no treatment of end-of-message
detection without an end marker on a fading channel. That is a statement about
this pass's lookups, not about the literature.

### 9.3 How a faded slot looks to an energy test

Part F illustrates the point with an idealised test: one slot of `N` tone
positions is summed and called "occupied" above a threshold that a truly quiet
slot exceeds with probability 1e-3; the transmission is sized so that an
unfaded slot is called occupied with probability 0.999. Probability that a
slot which does carry signal, attenuated by `A` dB throughout, is scored quiet
`[derived]`, illustrative, positions known, no search over candidates:

| fade depth over the slot | N = 320: scored quiet | two such slots in a row | N = 3,200: scored quiet | two in a row |
|---|---|---|---|---|
| 0 dB | 0.001 | 0.000 | 0.001 | 0.000 |
| 2 dB | 0.145 | 0.021 | 0.183 | 0.034 |
| 3 dB | 0.386 | 0.149 | 0.456 | 0.208 |
| 4 dB | 0.636 | 0.404 | 0.701 | 0.492 |
| 6 dB | 0.903 | 0.816 | 0.927 | 0.860 |
| 10 dB | 0.991 | 0.981 | 0.993 | 0.985 |

`[review inference]` The transition from "almost never" to "almost always" is
only a few decibels wide. A quiet test must be given either a signal sized
well above its threshold, or a window longer than the fades it must ride
through, or both; and a fade longer and deeper than both is, to the test, the
end of the message.

## 10 Sources and how each was read

Status words follow the brief. "Abstract only" means the abstract text as
indexed by OpenAlex unless another page is named. A DOI marked (C) was seen in
a Crossref registry record; one marked (O) was seen in the OpenAlex index
record for the work and not separately in the registry.

Opened (full text or the relevant sections):

1. I. Bar-David and S. Butman, "Performance of Coded, Noncoherent,
   Hard-Decision MFSK Systems", JPL Technical Report 32-1526, Vol. XIII, pp.
   82-91, 15 February 1973.
   <https://ipnpr.jpl.nasa.gov/progress_report/XIII/XIIIN.PDF>. Scanned pages
   82-86 read; later figures not read.
2. B. K. Levitt, "FH/MFSK Performance in Multitone Jamming", JPL Publication
   84-90, 15 January 1985.
   <https://ntrs.nasa.gov/api/citations/19850015886/downloads/19850015886.pdf>.
   Journal version IEEE JSAC 3(5), 1985, DOI 10.1109/JSAC.1985.1146253 (O).
   Read as extracted text of a scan; equations partly illegible, Table 6 and
   prose legible.
3. M. A. Richards, "Noncoherent Integration Gain, and its Approximation",
   technical memorandum, 9 June 2010. Copy read at
   <https://e2e.ti.com/cfs-file/__key/communityserver-discussions-components-files/1023/Noncoherent_2D00_Integration_2D00_Gain_2D00_Approximations.pdf>.
   All 10 pages.
4. MathWorks, "Introduction to Pulse Integration and Fluctuation Loss in
   Radar", documentation page.
   <https://de.mathworks.com/help/radar/ug/introduction-to-integration-and-fluctuation-losses-in-radar.html>.
   Read through a page summariser.
5. M. K. Sue, T. Peng and E. J. Wyatt, "A New Approach in Spacecraft
   Monitoring for Efficient Use of the Deep Space Network", TDA Progress
   Report 42-130, 15 August 1997.
   <https://ipnpr.jpl.nasa.gov/progress_report/42-130/130E.pdf>. Signalling
   and detection sections.
6. E. Satorius, P. Estabrook, J. Wilson and D. Fort, "Direct-to-Earth
   Communications and Signal Processing for Mars Exploration Rover Entry,
   Descent, and Landing", IPN Progress Report 42-153, 15 May 2003.
   <https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf>. Sections I
   to V.
7. X. Nikolakopoulos, "Optimum Codes for FFH/BFSK Receivers with
   Self-Normalization Combining and Hard Decision Decoding in Fading
   Channels", M.S. thesis, Naval Postgraduate School, March 1997.
   <https://archive.org/download/optimumcodesforf00niko/optimumcodesforf00niko.pdf>.
   Abstract, introduction and conclusions as extracted text.
8. S. J. Franke and J. H. Taylor, "Open Source Soft-Decision Decoder for the
   JT65 (63,12) Reed-Solomon Code", QEX, May/June 2016, pp. 8-17.
   <https://wsjt.sourceforge.io/FrankeTaylor_QEX_2016.pdf>.

Abstract only:

9. W. E. Stark, "Coding for Frequency-Hopped Spread-Spectrum Communication
   with Partial-Band Interference - Part I: Capacity and Cutoff Rate", IEEE
   Trans. Commun. 33(10), 1036-1044, 1985. DOI 10.1109/TCOM.1985.1096223 (O).
10. W. E. Stark, same title, "Part II: Coded Performance", 33(10), 1045-1057,
    1985. DOI 10.1109/TCOM.1985.1096224 (O).
11. W. E. Stark, "Capacity and Cutoff Rate of Noncoherent FSK with
    Nonselective Rician Fading", IEEE Trans. Commun. 33(11), 1153-1159, 1985.
    DOI 10.1109/TCOM.1985.1096232 (C).
12. R. J. McEliece and W. E. Stark, "Channels with block interference", IEEE
    Trans. Inf. Theory 30(1), 44-53, 1984. DOI 10.1109/TIT.1984.1056848 (C).
13. W. E. Stark and R. J. McEliece, "On the capacity of channels with block
    memory", IEEE Trans. Inf. Theory 34(2), 322-324, 1988. DOI 10.1109/18.2642
    (O).
14. M. B. Pursley and W. E. Stark, "Performance of Reed-Solomon Coded
    Frequency-Hop Spread-Spectrum Communications in Partial-Band
    Interference", IEEE Trans. Commun. 33(8), 767-774, 1985. DOI
    10.1109/TCOM.1985.1096386 (C).
15. C. M. Keller and M. B. Pursley, "Clipped Diversity Combining for Channels
    with Partial-Band Interference - Part I: Clipped-Linear Combining", IEEE
    Trans. Commun. 35(12), 1320-1328, 1987. DOI 10.1109/TCOM.1987.1096711 (C).
16. C. M. Keller and M. B. Pursley, same title, "II. Ratio-statistic
    combining", 37(2), 145-151, 1989. DOI 10.1109/26.20082 (C).
17. J. S. Lee, R. H. French and L. E. Miller, "Probability of Error Analyses
    of a BFSK Frequency-Hopping System with Diversity Under Partial-Band
    Jamming Interference - Part I: Performance of Square-Law Linear Combining
    Soft Decision Receiver", IEEE Trans. Commun. 32(6), 645-653, 1984. DOI
    10.1109/TCOM.1984.1096128 (C).
18. J. S. Lee, L. E. Miller and Y. K. Kim, same series, Part II (square-law
    nonlinear combining), 32(12), 1243-1250, 1984. DOI
    10.1109/TCOM.1984.1096018 (O).
19. L. E. Miller, J. S. Lee and A. P. Kadrichu, same series, Part III
    (square-law self-normalizing receiver), 34(7), 669-675, 1986. DOI
    10.1109/TCOM.1986.1096609 (C).
20. J. S. Lee, R. H. French and L. E. Miller, "Error-correcting codes and
    nonlinear diversity combining against worst case partial-band noise
    jamming of frequency-hopping MFSK systems", IEEE Trans. Commun. 36(4),
    471-478, 1988. DOI 10.1109/26.2772 (C).
21. A. J. Viterbi, "A Robust Ratio-Threshold Technique to Mitigate Tone and
    Partial Band Jamming in Coded MFSK Systems", MILCOM 1982, pp. 22.4-1 to
    22.4-5. DOI 10.1109/MILCOM.1982.4805943 (C).
22. C. W. Baum and M. B. Pursley, "Bayesian methods for erasure insertion in
    frequency-hop communication systems with partial-band interference", IEEE
    Trans. Commun. 40(7), 1231-1238, 1992. DOI 10.1109/26.153368 (C). Also
    C. W. Baum, Ph.D. thesis, University of Illinois, 1992 (abstract as
    indexed).
23. R. C. Robertson and T. T. Ha, "Error probabilities of fast
    frequency-hopped MFSK with noise-normalization combining in a fading
    channel with partial-band interference", IEEE Trans. Commun. 40(2),
    404-412, 1992. DOI 10.1109/26.129202 (C).
24. K. S. Gong, "Performance of Diversity Combining Techniques for FH/MFSK in
    Worst Case Partial Band Noise and Multi-Tone Jamming", MILCOM 1983, pp.
    17-21. DOI 10.1109/MILCOM.1983.4794654 (O).
25. T. A. Gulliver and E. B. Felstead, "Anti-jam by fast FH NCFSK - myths and
    realities", MILCOM 1993, vol. 1, 187-191. DOI 10.1109/MILCOM.1993.408523
    (C). Also Felstead and Gulliver, MILCOM 1995, DOI
    10.1109/MILCOM.1995.483273 (O).
26. J. H. Kang and W. E. Stark, "Turbo codes for noncoherent FH-SS with
    partial band interference", IEEE Trans. Commun. 46(11), 1451-1458, 1998.
    DOI 10.1109/26.729389 (C).
27. S. Cheng, M. C. Valenti and D. Torrieri, "Robust Iterative Noncoherent
    Reception of Coded FSK over Block Fading Channels", IEEE Trans. Wireless
    Commun. 6(9), 3142-3147, 2007. DOI 10.1109/TWC.2007.06020004 (C).
28. D. Torrieri, S. Cheng and M. C. Valenti, "Robust Frequency Hopping for
    Interference and Fading Channels", IEEE Trans. Commun. 56(8), 1343-1351,
    2008. DOI 10.1109/TCOMM.2008.060549 (O).
29. M. C. Valenti and S. Cheng, "Iterative demodulation and decoding of
    turbo-coded M-ary noncoherent orthogonal modulation", IEEE JSAC 23(9),
    1739-1747, 2005. DOI 10.1109/JSAC.2005.853794 (C).
30. A. Guillen i Fabregas and A. J. Grant, "Capacity Approaching Codes for
    Non-Coherent Orthogonal Modulation", IEEE Trans. Wireless Commun. 6(11),
    4004-4013, 2007. DOI 10.1109/TWC.2007.06040154 (C).
31. S. A. Butman, I. Bar-David, B. K. Levitt, R. F. Lyon and M. J. Klass,
    "Design Criteria for Noncoherent Gaussian Channels with MFSK Signaling and
    Coding", IEEE Trans. Commun. 24(10), 1078-1088, 1976. DOI
    10.1109/TCOM.1976.1093213 (O). NASA record
    <https://ntrs.nasa.gov/citations/19760064511> (opened; no download).
32. J. K. Omura and B. K. Levitt, "Coded Error Probability Evaluation for
    Antijam Communication Systems", IEEE Trans. Commun. 30(5), 896-903, 1982.
    DOI 10.1109/TCOM.1982.1095544 (C).
33. B. K. Levitt, "Strategies for FH/MFSK Signaling with Diversity in
    Worst-Case Partial-Band Noise", IEEE JSAC 3(5), 622-626, 1985. DOI
    10.1109/JSAC.1985.1146252 (O).
34. H. M. Kwon, "Capacity and cutoff rate of coded FH/MFSK communications with
    imperfect side information generators", IEEE JSAC 8(5), 750-761, 1990.
    DOI 10.1109/49.56382 (O).
35. P. J. Crepeau, "Performance of FH/BFSK with generalized fading in worst
    case partial-band Gaussian interference", IEEE JSAC 8(5), 1990. DOI
    10.1109/49.56393 (O).
36. H. H. Ma and M. A. Poole, "Error-Correcting Codes Against the Worst-Case
    Partial-Band Jammer", IEEE Trans. Commun. 32(2), 124-133, 1984. DOI
    10.1109/TCOM.1984.1096036 (C).
37. K. Cheun and W. E. Stark, "Probability of error in frequency-hop
    spread-spectrum multiple-access communication systems with noncoherent
    reception", IEEE Trans. Commun. 39(9), 1400-1410, 1991. DOI
    10.1109/26.99146 (C).
38. M. B. Pursley and C. S. Wilkins, "An investigation of relationships
    between side information and information rate in slow-frequency-hop
    communications", MILCOM 1997, vol. 2, 545-549. DOI
    10.1109/MILCOM.1997.646560 (C).
39. T. G. Macdonald and M. B. Pursley, "Staggered interleaving and iterative
    errors-and-erasures decoding for frequency-hop packet radio", IEEE Trans.
    Wireless Commun. 2(1), 92-98, 2003. DOI 10.1109/TWC.2002.806368 (C).
40. J. Park, G. Kim, H.-Y. Song, C. Kim and J.-S. No, "Analysis of Iterative
    Erasure Insertion and Decoding of FH/MFSK Systems without Channel State
    Information", Security and Communication Networks, 2018. DOI
    10.1155/2018/7318043 (O).
41. T. Matsumoto and A. Higashi, "Performance analysis of RS-coded M-ary FSK
    for frequency-hopping spread spectrum mobile radios", IEEE Trans. Veh.
    Technol. 41(3), 266-270, 1992. DOI 10.1109/25.155973 (O).
42. R. J. McEliece and E. R. Rodemich, "A Study of Optimal Abstract Jamming
    Strategies vs. Noncoherent MFSK", MILCOM 1983. Record
    <https://authors.library.caltech.edu/93895> (record page opened; abstract
    only). It concludes that tone interferers are optimal against conventional
    MFSK and that random amplitude modulation by the communicator gains 3 dB
    `[derived]` by the source.
43. W. J. Albersheim, "A closed-form approximation to Robertson's detection
    characteristics", Proc. IEEE 69(7), 839, 1981. DOI 10.1109/PROC.1981.12082
    (C).
44. B. K. Guepie, L. Fillatre and I. Nikiforov, "Sequential Detection of
    Transient Changes", Sequential Analysis 31(4), 528-547, 2012. DOI
    10.1080/07474946.2012.719443 (C).
45. G. Sokolov, V. S. Spivak and A. G. Tartakovsky, "Detecting an intermittent
    change of unknown duration", Sequential Analysis 42(3), 269-302, 2023. DOI
    10.1080/07474946.2023.2211126 (C). <https://arxiv.org/abs/2210.17342>.
46. L. Xie, S. Zou, Y. Xie and V. V. Veeravalli, "Sequential (Quickest) Change
    Detection: Classical Results and New Directions", IEEE JSAIT 2(2),
    494-514, 2021. DOI 10.1109/JSAIT.2021.3072962 (C).
    <https://arxiv.org/abs/2104.04186>.
47. D. Gomez-Casco, J. A. Lopez-Salcedo and G. Seco-Granados, "Optimal
    Post-Detection Integration Techniques for the Reacquisition of Weak GNSS
    Signals", IEEE Trans. Aerosp. Electron. Syst. 56(3), 2302-2311, 2020. DOI
    10.1109/TAES.2019.2948449 (C). <https://arxiv.org/abs/1810.04085>.
48. D. Borio, C. O'Driscoll and G. Lachapelle, "Coherent, Noncoherent, and
    Differentially Coherent Combining Techniques for Acquisition of New
    Composite GNSS Signals", IEEE Trans. Aerosp. Electron. Syst. 45(3),
    1227-1240, 2009. DOI 10.1109/TAES.2009.5259196 (C).
49. M. A. Soriano and others, "Direct-to-Earth communications with Mars
    Science Laboratory during Entry, Descent, and Landing", IEEE Aerospace
    Conference 2013. DOI 10.1109/AERO.2013.6496816 (O). The abstract confirms
    that the same form of tone signalling was used and decoded in real time in
    2012; it gives no performance figure.
50. J. Sheltry, "Performance of a fast frequency-hopped noncoherent MFSK
    receiver over Rician fading channels with either partial-band interference
    or multi-tone interference", thesis, Naval Postgraduate School, 1994
    (abstract as indexed): with fixed energy per hop the energy per symbol
    grows with diversity, and the linear receiver improves somewhat but stays
    significantly degraded by partial-band interference.

Second-hand or snippet only:

51. A. J. Viterbi and I. M. Jacobs, "Advances in Coding and Modulation for
    Noncoherent Channels Affected by Fading, Partial Band, and
    Multiple-Access Interference", Advances in Communication Systems, Vol. 4,
    Academic Press, 1975, pp. 279-308. Abstract through a search summary;
    results second-hand through Levitt 1985 and Crepeau 1990.
52. S. W. Houston, "Modulation techniques for communication, Part I: Tone and
    noise jamming performance of spread spectrum M-ary FSK and 2, 4-ary DPSK
    waveforms", NAECON 1975, pp. 51-58. Second-hand through Levitt 1985.
53. W. E. Stark, "Coding for Frequency-Hopped Spread-Spectrum Channels With
    Partial-Band Interference", thesis, University of Illinois, 1982.
    <https://www.ideals.illinois.edu/items/69412> (access error). Statements
    in 5.4 are from search-result summaries of this record.
54. "Capacity and coding in the presence of fading and jamming", National
    Telecommunications Conference 1981, vol. 1.
    <https://ui.adsabs.harvard.edu/abs/1981ntc.....1....7S/abstract>.
    Attributed to Stark by the search summary; snippet only.
55. M. K. Simon, J. K. Omura, R. A. Scholtz and B. K. Levitt, Spread Spectrum
    Communications, Computer Science Press, 1985, Vol. II, Ch. 2. Second-hand
    through Levitt 1985.

## 11 What the literature supports about the cost of losing a fraction p of the tones

Each statement carries its conditions. "Model" means: orthogonal tones,
square-law detection, white Gaussian noise of equal power in every bin, lost
tones carrying noise only, no interference, loss confined to the tones of one
decision.

### 11.1 Loss unknown to the receiver, plain energy summation

- The cost is `10 log10(1/(1-p))` dB of per-tone signal-to-noise ratio:
  1.25 dB for a quarter, 3.01 dB for a half, 6.02 dB for three quarters, 10 dB
  for nine tenths. `[derived]` from a `[proven]` distribution property; exact
  in the model at every `N` and every per-tone ratio (4.4, 4.5).
- Equivalently, plain summation responds to a loss pattern only through the
  **total energy** received in the tones of the decision. Losing half the
  tones at full strength and receiving all tones 3 dB weaker are the same
  event to this receiver. For partial attenuation the equivalent uniform gain
  is the mean power gain.
- At the level of capacity, an unknown loss that is independent from symbol
  to symbol costs the same in the small-signal regime (`[derived]`: capacity
  falls as `(1-p)^2`) and close to it at `Es/N0 = -4 dB` (`[simulated]`:
  3.04 dB for a half, 5.91 dB for three quarters, M = 256). No combining rule
  can beat the plain sum by more than these differences when the loss has no
  memory (6.3).
- No opened source states this result for signal loss. The interference
  literature states the opposite for its own case: plain summation without
  side information gains nothing from diversity against a worst-case
  partial-band interferer (Lee, French and Miller 1984, abstract). Both are
  consistent with 2.3.

### 11.2 Loss known to the receiver

- The cost lies between `5 log10(1/(1-p))` dB (small-signal limit) and
  `10 log10(1/(1-p))` dB (strong tones). For half the tones: 2.3 dB at a
  per-tone ratio of +7 dB, 1.9 dB at -1 dB, 1.7 dB at -6 dB, 1.5 dB in the
  limit `[derived]` (4.5).
- The saving against 11.1 is the radar collapsing loss, at most
  `5 log10(1/(1-p))` dB: 1.5 dB for a half, 3 dB for three quarters.
- At the level of capacity the known-loss channel has capacity `(1-p) C(s)`
  `[proven]`. For a code of **low** rate this reproduces the small-signal
  cost (`[simulated]`: 1.68 dB for a half at `Es/N0 = -4 dB`, M = 256). For a
  code near the **optimum** rate the cost exceeds the energy removed, because
  the surviving symbols must carry a higher rate (`[simulated]`: 3.58 dB for
  a half at a reference `Es/N0 = 6 dB`, M = 256; 4.31 dB at 3 dB, M = 2), and
  a loss beyond `1 - R/log2 M` cannot be paid for at any signal-to-noise
  ratio.
- The interference literature's corresponding statement, with optimum
  repetition and perfect side information, is a 3 dB loss in the error
  exponent against a worst-case concentrated interferer (`[bound]`, Levitt
  1985 after Viterbi and Jacobs). That is a different quantity, an
  adversary's best choice of fraction, and it should not be read as the cost
  of a given `p`.

### 11.3 A robust rule and no knowledge

- For interference, the literature supports robust rules without side
  information in words: self-normalising combining achieves diversity gain
  without knowledge of signal or interference levels (Miller, Lee and
  Kadrichu 1986); ratio-statistic combining is judged very good against
  partial-band interference with fading (Keller and Pursley 1989); with soft
  decisions the difference between imperfect and perfect state information is
  negligible (Kwon 1990). All abstract only; no decibel figure was read.
- For signal loss, the supported statements are `[derived]` and
  `[simulated]` for this review. With no memory in the loss, the cost stays
  at the value of 11.1. With losses in blocks, a soft-limited likelihood rule
  recovers part of the gap to 11.2: about three quarters of the 1.5 dB gap
  when a word holds two blocks, about two fifths when it holds eight, about a
  tenth when it holds sixty-four (6.3). The governing quantity is the
  deflection carried by one surviving block.
- The general principle behind this is that capacity without side
  information grows with the memory length of the channel state (McEliece and
  Stark 1984, abstract); its practical form is state estimation per block
  inside an iterative decoder (6.1, rule R9).
- `[review inference]` A robust rule cannot be expected to deliver the
  known-loss figures of 11.2 for losses much shorter than a large part of a
  word when tones are below the noise (7.4).

### 11.4 Low against high per-tone signal-to-noise ratio

- 11.1 does not change with the per-tone ratio. It is exact everywhere.
- 11.2 changes: the benefit of knowing the pattern grows as tones weaken,
  from about 0.7 dB of the 3 dB at +7 dB per tone to the full
  `5 log10(1/(1-p))` below about -10 dB per tone.
- The combining loss itself is the dominant low-ratio effect: the total
  energy needed grows as `N^(1-alpha)` with local `alpha` falling from about
  0.8 at `N = 4` to 0.5 (4.4), and the capacity-level energy per bit grows as
  `1/s` (3.5). Richards (opened) supports the trend and the 0.5 limit; radar
  practice quotes 0.6 to 0.8 for its own range.
- A coherent sum is different in kind: unknown loss costs twice the decibels
  of the energy removed, known loss exactly the energy removed (4.5).
- Fielded evidence in the same direction: a low-rate noncoherent 64-tone mode
  decoded slightly better under slow Rayleigh fading than without fading
  near threshold when soft information was used (Franke and Taylor 2016,
  `[simulated]`).

### 11.5 What noise-only tones do to false admission and to the detection of quiet

- Within a word, noise-only tones add the same noise to the statistic of
  every candidate. They do not favour a wrong candidate; they lower the
  transmitted candidate toward the crowd `[review inference]` from 4.4.
- A word whose tones are **all** lost presents the decoder with noise only.
  The largest of the candidate sums is then a random word. Whether it is
  admitted depends only on the admission test: with per-candidate false-alarm
  probability `a` and `W` candidates, the probability that some candidate
  passes is `1 - (1-a)^W`, about `W a` `[derived]`. The literature treats
  this as the choice between an error and an erasure: a decoder that can
  declare "no decision" turns a wrong word, which costs two units of
  redundancy in an errors-and-erasures code, into an erasure, which costs one
  (1.2, 7.3). Franke and Taylor accept a word only when the best candidate's
  sum stands clear of the second best by a set ratio; that is Viterbi's ratio
  test applied where the ratio is large, at the word (7.3).
- A slot faded by more than a few decibels beyond the design point of an
  energy test is scored as quiet with high probability (9.3, `[derived]`,
  illustrative), and during a fade that removes the signal the observations
  are identical in distribution to those after the end of the transmission
  (9.2). Change-detection theory offers the window-limited test and the
  worst-case miss criterion for a change of finite duration; it does not
  offer a way to distinguish the two cases from the absent interval alone.

### 11.6 What the evidence favours and rules out (inference, with conditions)

All `[review inference]`. None of this is a design, and better arrangements
than any considered here may exist.

1. **Favoured:** the reading that a decibel margin buys an equal number of
   decibels of interruption, provided the interruption is shared evenly among
   the words. Under plain energy summation this is exact in the model: 3 dB
   of margin pays for the loss of any half of the tones of a word, 13 dB for
   any 95 percent. The evidence therefore locates the shortfall reported in
   the brief in how a loss is **distributed over decisions**, not in the
   combining rule. A loss spread over many words costs each its share; a loss
   that falls on one word costs that word everything.
2. **Favoured, as a secondary gain:** using knowledge of the loss where it
   can be had. It is worth up to `5 log10(1/(1-p))` dB when tones are weak,
   and it is available only at the scale of a large part of a word (7.4) or
   as a soft per-block estimate (6.3).
3. **Not supported:** per-tone or per-label erasure decisions for tones below
   the noise; ratio-threshold or self-normalising rules applied per tone as a
   defence against signal loss; counting threshold crossings in place of
   adding energies. Each depends on a per-symbol ratio near or above 0 dB.
4. **Supported only where the channel is not quiet:** clipping or
   normalising against a loud interferer. The literature is clear that plain
   summation fails there.
5. **Flagged:** a coherent branch loses twice the decibels of a square-law
   branch under unknown loss. Where both exist, the square-law branch is the
   one that degrades in proportion to the energy lost.
6. **Flagged:** the quiet test and the fade are the same observation. Any
   rule that ends a message on absence must be weighed against the duration
   distribution of fades supplied by the propagation reviews.

## 12 What this review does not establish

- It does not establish Stark's capacities, cutoff rates, optimum code rates
  or worst-case fractions for M-ary FSK, nor the decibel difference between
  "with" and "without" side information in the interference case. Parts I and
  II were read as abstracts.
- It does not establish the decibel gaps between clipped, self-normalising,
  noise-normalised, ratio-statistic, product and order-statistic combining
  and the ideal. Those are in figures that were not seen.
- It does not establish anything measured about signal loss in a noncoherent
  coded system. The statements of 4.4, 4.5, 6.3, 7.4, 9.3 and 11 for signal
  loss are calculations and simulations in a textbook model made for this
  review. No opened source states them for this case.
- The model excludes: interference; unequal or drifting noise level; fading
  within a tone; frequency and timing error; leakage between bins; any
  normalisation by a level estimated from the same data; the blind search
  over time, frequency and drift; and the structure of the modem's word code.
  In particular the pattern-independence result is proved for a competitor
  that shares no tone position with the transmitted word. Words that share
  labels are compared only on the positions where they differ, and a loss
  that falls disproportionately on those positions is worse than the average.
  How the modem's label code and copy order distribute a loss over competing
  words was not examined.
- The pairwise error targets (1e-3, 1e-6) and the detection settings are
  illustrative. The decibel costs depend on them only weakly, but the
  absolute thresholds are not the modem's.
- The capacity values are Monte Carlo estimates with about 0.1 dB of
  statistical error and were not compared with the published tables.
- Section 9 establishes that the theory names the problem and offers tests;
  it does not establish a tested procedure for ending a message without an
  end marker on a fading path.
- Nothing here addresses a loss that removes one or more whole words. That is
  the province of coding across words and of the interleaver reviews.

## 13 Searches not run

The allowance of about 14 web searches was used; registry and index lookups
(Crossref, OpenAlex) and direct fetches of known addresses were made beyond
it. Not searched:

- the Handbook's treatment of pulsed interference with interleaving (one
  search was run and did not surface the text);
- Marcum and Swerling, DiFranco and Rubin, Barton or Skolnik on the collapsing
  loss, and any radar treatment of binary integration at per-sample ratios
  far below 0 dB;
- optimum diversity for noncoherent orthogonal signalling in Rayleigh fading
  (Pierce; Wozencraft and Jacobs), where the reviewer recalls, unverified, an
  optimum mean energy per branch of about three times the noise density;
- Hagenauer and Lutz on erasure declaration for mobile satellite channels;
- signal blockage during long noncoherent accumulation in satellite
  navigation receivers (one search returned mechanism-level material only);
- end-of-transmission and departure detection in spectrum sensing, and
  hang-time rules in voice and packet systems;
- flight results of the Deep Space One beacon experiment, and the Mars Science
  Laboratory entry report beyond its abstract;
- order-statistic and product combining receivers by name;
- the amateur weak-signal literature beyond one paper (averaging of repeated
  transmissions, other tone modes).

## 14 Sources named but not opened

Every source listed as "abstract only" in section 10 (items 9 to 50) was not
opened in full text. In addition, the following are named in this review or in
the task and were not opened at all:

- Simon, Omura, Scholtz and Levitt, Spread Spectrum Communications (Handbook);
  Viterbi and Jacobs 1975 (full chapter); Houston 1975.
- Stark's 1982 thesis and Keller's 1985 thesis (University of Illinois record
  pages returned access errors); the open copy of Stark and McEliece 1988 at
  the Caltech repository (the fetch was redirected and the text not read).
- J. I. Marcum, "A statistical theory of target detection by pulsed radar",
  IRE Trans. Information Theory 6(2), 1960, DOI 10.1109/TIT.1960.1057560 (C),
  registry record only; Swerling's fluctuation models; DiFranco and Rubin,
  Radar Detection; Barton, Radar Equations for Modern Radar (2013); Peebles,
  Radar Principles; D. W. Tufts and A. J. Cann, "On Albersheim's Detection
  Equation", IEEE Trans. AES 19(4), 643-646, 1983, DOI
  10.1109/TAES.1983.309356 (C), registry record only; Shnidman 1989 and 2002;
  Meyer and Mayer 1973 (the last three as cited by Richards).
- E. S. Page, "Continuous Inspection Schemes", Biometrika 41(1/2), 100-115,
  1954, DOI 10.2307/2333009 (C), registry record only.
- Y.-S. Shen and S.-L. Su, "Performance analysis of an FFH/BFSK receiver with
  product-combining in a fading channel under multitone interference", MILCOM
  2002, DOI 10.1109/MILCOM.2002.1179595 (C); K. C. Teh, A. C. Kot and K. H.
  Li, "Partial-band jammer suppression in FFH spread-spectrum system using
  FFT", IEEE Trans. Veh. Technol. 48(2), 478-486, 1999, DOI 10.1109/25.752571
  (C). Titles only.
- W. J. Hurd, P. Estabrook, C. S. Racho and E. H. Satorius, "Critical
  spacecraft-to-Earth communications for Mars Exploration Rover (MER) entry,
  descent and landing", IEEE Aerospace Conference 2002, DOI
  10.1109/AERO.2002.1035261 (C), registry record only.
- Trumpis 1982 and Levitt and Omura 1981 (as cited by Levitt 1985); other
  Naval Postgraduate School theses on fast-hopped FSK surfaced by searches
  (Kragh 1994; Riley 1991; Briske 1991), seen as search snippets.
- Yang and Hanzo 2002 on ratio-threshold erasure insertion (the repository
  refused the fetch); a DTIC report on diversity combining (unreachable).
- S. Verdu, "Spectral efficiency in the wideband regime", IEEE Trans. Inf.
  Theory 48(6), 2002, DOI 10.1109/TIT.2002.1003824 (C): relevant to 3.5 but
  in another reviewer's scope.

## 15 Contradictions and doubts

### 15.1 Is the noncoherent combining loss real?

Lee, French and Miller (1984), Levitt (1985), Viterbi (1982) and Richards
(2010) treat it as real. Gulliver and Felstead (1993, abstract) write that
the "noncoherent combining loss for diversity combining is shown not only to
be false", that diversity combining outperformed coherent combining for the
interference they considered, and that there is no optimum diversity. The
same abstract gives the resolution: practical fast hopping keeps the hop rate
constant and lowers the data rate as needed, so energy per **hop**, not per
bit, is the fair measure. With the energy per hop fixed, each added hop adds
energy and always helps. With the energy per bit fixed, each added hop thins
the energy and the loss appears. Sheltry's thesis abstract says the same.
Both pictures occur here: adding copies of a tone of fixed length is the
first; cutting a word of fixed length into more, shorter tones is the second.
The numbers of 4.4 are stated as total energy against `N` and can be read
either way.

### 15.2 Is the integration exponent 0.5?

Richards writes that the common statement that the gain equals the square
root of N fails in his example, and the MathWorks page gives `N^0.6` to
`N^0.8`.
Richards also states the asymptote 0.5 at very low single-sample ratio. There
is no contradiction: the radar figures are overall exponents from `N = 1` at
per-sample ratios near or above 0 dB. For tones 10 to 20 dB below the noise
the local exponent is 0.50 to 0.53 (4.4), and the square-law relations of 4.5
apply almost exactly.

### 15.3 Does side information help?

Stark, Pursley, Keller, Baum and Kwon treat side information as valuable.
Gulliver and Felstead report it to be of little or no value for the
interference they consider once good nonlinear combining is used. Kwon finds
imperfect and perfect state information equivalent with soft decisions. Cheun
and Stark find that erasing with **perfect** side information can be much
worse than hard decisions without it. Read together: side information is
worth most to receivers that would otherwise be dominated by loud symbols; a
receiver whose metric is already robust, or whose bad symbols are merely weak,
gains little from a hard erase and more from a soft weight. For signal loss in
white noise this review's own figure for the value of perfect knowledge is at
most `5 log10(1/(1-p))` dB.

### 15.4 The worst-case fraction depends on the order of play and on fading

Levitt's companion paper states that the classical optimum-diversity solution
is not a saddle point. Crepeau finds that the worst-case fraction grows with
fading severity and that broadband interference is worst in Rayleigh fading.
The 3 dB coefficient of 5.1 is therefore a statement about one ordering of
choices in a non-fading channel, obtained from Chernoff bounds that Pursley
and Stark warn are very poor for M-ary signalling in many cases. It should be
quoted with those three qualifications.

### 15.5 Between sources and the brief

- The brief calls a lost symbol the milder case compared with a jammed one.
  The evidence supports this for plain summation (no catastrophic failure,
  cost equal to the energy lost). It does not support it for obtaining side
  information: a jammed symbol announces itself, a lost weak tone does not
  (2.3, 7.4). In that one respect signal loss is the harder case.
- The brief's aim that with 3 dB of margin the loss of any half of the
  message should still leave it receivable is met exactly by plain summation
  **within a word** in the model (11.1). "Any half of the message" also
  includes the first half or the middle half, which removes whole words; no
  combining rule addresses that, and this review found nothing in its scope
  that does.
- The brief says the receiver has coherent branches where the path allows.
  The square-law results here do not transfer to those branches; 4.5 gives
  the different law.
- The brief describes each tone as often far below the noise. The capacity
  literature places the efficient operating point several decibels above the
  noise per symbol (3.5). The gap is an energy-per-bit penalty of roughly the
  number of decibels by which the tone is below the noise plus several more.
  The literature's condition for avoiding it is a tone as long as the
  coherence time allows (Butman and others 1976); whether the modem's tone
  lengths are at that limit is a question for the propagation and repository
  reviews.

### 15.6 Doubts about this review's own material

- Levitt (1985) and the 1997 thesis were read as extracted text of scans;
  the error rate attached to Levitt's 35 dB example differs between the body
  text and the scanned caption, and the body text was followed.
- Statements from the MathWorks page came through a page summariser and
  should be re-read at the address before being relied on in detail.
- The attribution of the 1981 conference paper to Stark, and the two thesis
  statements in 5.4, rest on search-result summaries.
- The soft-limited rule of 6.3 was simulated with Gaussian block statistics
  and a known prior; its ranking is robust, its decibels are indicative.
- The DOIs marked (O) in section 10 were seen in an index record, not in the
  registry, and should be confirmed at the registry before reuse.

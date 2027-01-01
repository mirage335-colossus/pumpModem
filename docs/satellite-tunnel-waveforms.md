# Satellite Tunnel waveform and payload findings

**Keep standard Rapid and one integrated Wide IF receiver for SONATE-2.**
Printable APRS words can concentrate energy at chosen frequencies, but
decoding just those lines lost weak messages. Using more of the waveform
recovered them without a repeatable advantage over standard Rapid.
Prioritize carrier and timing estimation, phase tracking and efficient
matching of the regenerated signal. Reconsider a new payload under the
[comparison criteria below](#re-entry-criteria).

This note covers the format studies through `e92661b3` and the
[unified Rapid receiver](validation.md#unified-rapid-if-acquisition) tested
on 1 January 2027. The alternative payloads are offline research fixtures.
None was sent through SONATE-2 or offered as a GUI wire format.

## The relay determines which waveform survives

The relay type determines which signal the downlink receiver can match.

| Path | What crosses the relay | What the payload designer can shape |
| --- | --- | --- |
| Transparent FM voice repeater | The received audio/FM waveform is repeated, with relay filtering, gain and a new RF carrier | The continuous FM input waveform, including its tone phases |
| SONATE-2 APRS digipeater | AX.25 is detected and checked, then the packet is sent as newly generated Bell 202 audio and newly modulated RF | Packet bits, which determine the regenerated audio after framing, bit stuffing and modulation |

The [Matrix FM exciter](../src/matrix/fm_exciter.hpp) controls the relative
amplitudes and phases of up to six harmonics within the
[modeled voice passband](channel-models.md#matrix-satellite-fm-and-limiting-relays).
It directs coherent power toward the desired first sideband. SONATE-2
discards the uplink audio and RF phase when it recovers the packet.
The sender can choose a sequence of tones through the payload, but the
spacecraft chooses the oscillator, deviation and filtering. Making the
station's audio asymmetric cannot carry that shape through packet decoding.

For the same reason, the receiver comparison is made at the regenerated
downlink IF and keeps carrier uncertainty and acquisition in scope. A
transmitter may know the packet it sent, but the receiving site does not
know the repeater's post-decode RF phase, exact carrier, filtering or
frequency error. A tone score with oracle symbol timing or oracle phase is
not an acquisition result.

**Select a waveform model by the regenerated downlink.** The uplink must
independently satisfy the relay's input modem. The [Tunnel catalog](../src/tunnel/mission.cpp)
contains two ISS ARISS packet frequencies and SONATE-2, all using
[1,200-baud AFSK over FM](satellite-tunnel.md#relay-profiles-and-observations).
That common format does not establish identical filtering or phase behavior.
The SONATE-2 tests do not qualify an ISS implementation.
[AMSAT's digipeater catalog](https://www.amsat.org/live-digipeater-satellites/)
also lists IO-86 and NO-44 as 1,200-baud AFSK/APRS, but KNACKSAT-2 as
9,600-baud FSK and AO-129 as GMSK with special framing. The latter two
lack this Bell 202 audio stage. [Earlier APRS experiments](https://www.aprs.org/PFS3.html)
used PSK on AO-16 and IO-26. These examples concern modulation only,
with no implication of current activation or application support.

### Why a long Bell tone does not select one RF sideband

At 1,200 baud, each Mark (M) spans one cycle at 1,200 Hz and each Space
(S) spans 11/6 cycles at 2,200 Hz. With an incoming Mark, the
[Rapid data alphabet](../src/tunnel/symbols.cpp) produces these sequences
in transmission order. An incoming Space interchanges M and S.

| Character | NRZI tones | Five-bit hold |
| --- | --- | --- |
| `<` | `S M M M M M S M` | Mark |
| `{` | `M M S S S S S M` | Space |

Both characters avoid stuffing within the data run and restore the
incoming NRZI state. The hold lasts 4.167 ms. Replacing three Mark bits
with Space adds 2½ audio cycles, leaving a half-cycle phase difference.
[Rapid](../src/tunnel/sonate_signal.cpp) exploits that phase
relationship across characters. It does not send a slow, uninterrupted
RF tone. [AX.25 §§3.6–3.8](https://files.tapr.org/tech_docs/AX25/AX25.2.2.pdf)
requires a zero after five successive ones in the data, and an NRZI
zero changes the tone. Even a sustained sinusoid through ideal FM would
give equal power at the two first-order sidebands.

Two uncertainties matter separately. Changing the entering NRZI state
swaps the tone sequence. Changing the starting **audio phase** by π
negates the same audio. In the [ideal FM model](../src/tunnel/rf_exciter.hpp),
after removing the common carrier this conjugates the RF envelope up to
a constant phase, swapping the upper and lower spectra. If both phases
are equally likely, a fixed payload has equal mean power on the two
sides. An individual reply can still favor one side. A design that relies
on picking that side must demonstrate how the receiver identifies it.

## What was tried

The canonical record is [Rapid regeneration and sideband concentration in
validation](validation.md#rapid-regeneration-and-sideband-concentration).
It describes the simulator, exact frame construction, training/holdout
separation, templates, measurements and original failures. The principal
native entry point is
[`tests/test_tunnel_regenerated.cpp`](../tests/test_tunnel_regenerated.cpp),
with frame construction in
[`tests/tunnel_regenerated_field.hpp`](../tests/tunnel_regenerated_field.hpp)
and the continuous RF exciter in
[`src/tunnel/rf_exciter.hpp`](../src/tunnel/rf_exciter.hpp). Those links
are experimental evidence and code, not GUI wire-format options.

### Printable transition maps

The first search kept the existing ten-character pilot, four lanes of 22,
21, 22 and 21 data characters, whitening, rate, and page coding. It
enumerated 7,744 printable maps satisfying a specific opposite-phase
transition rule. The score was a pairwise waveform distance and energy in
three contiguous FFT bins. Each pair could select its favorable side and
peak. That is a useful optimistic screening metric, but no fixed receiver
knows those per-pair choices. The selected stronger-band map improved the
best three-bin holdout score by 0.43 dB and the stronger-band mean by only
0.052 dB. Maximizing imbalance instead lost 11.5% of full waveform
separation. In blind scheduled-IF trials, several maps acquired enough
pilots to recover a page on a draw where the isolated standard matcher
initially missed acquisition. [A later timing fit](validation.md#rapid-if-clock-recovery)
recovered that draw with the existing alphabet. The integrated receiver
already verified it. These trials did not establish a sensitivity threshold.

### Inverse-designed printable FSK words

The next search kept the pilot and protected-byte positions, but mapped
each protected byte to two 16-way printable symbols. Each 10- or
11-character word carries four bits in 66.7 or 73.3 ms. This preserves
the 96-character field duration, but the data alphabet is **not compatible
with standard Rapid**. AX.25 framing,
stuffing, FCS and FM regeneration were included in the RF checks.

The [word search](../tests/tunnel_inverse_trellis.hpp) allows 89 printable
characters that avoid stuffing within the word. The nominal Bell phase
at a bit boundary depends on the Space count modulo six. Together with
the two NRZI states this gives 12 states for the ideal continuous-phase
model. Dynamic programming over whole words therefore tests a much wider
family than substituting a character at each Rapid transition.

The [directional bounds](validation.md#inverse-synthesis-of-printable-fsk-words)
allow a different word for every known phase, entering state and target.
At 1,500 Hz deviation and one-bin spacing the relaxed upper bounds on
**mean power in one specified signed line** were 5.580% for the 1,200 Hz
grid and 3.422% for the 1,700 Hz grid. Requiring word closure reduced
them to 5.192% and 3.257%. These are conditional averages over the tested
frequencies, phases and lengths. They do not bound every frequency,
every possible payload or the total power on both sides.

A separate simulation fixed one word per length and symbol across launch
states, varied deviation over 1,250, 1,650 and 1,875 Hz and measured the
regenerated RF at known word boundaries. Each row uses one-bin spacing
and 3,072 correlated symbol observations. Percentages refer to total RF
power. The paired column sums the two target lines.

| Grid center | Upper | Lower | Paired | Correct paired symbols |
| --- | ---: | ---: | ---: | ---: |
| 1,200 Hz | 4.60% | 4.59% | 9.19% | 3,008 / 3,072 |
| 1,700 Hz | 3.00% | 2.99% | 6.00% | 3,072 / 3,072 |

The 1,200 Hz design put more energy on target but confused more symbols.
Optimizing the stronger side increased its mean from 4.91% to 5.08%
while correct paired decisions fell to 3,004. The stronger-side power
metric lets the evaluator choose the better side for each true symbol.
The blind receiver has no such information. Values are rounded independently.

In the [blind page tests](validation.md#inverse-synthesis-of-printable-fsk-words),
one mirrored pair per symbol recovered only 17 of 56 admitted bytes
at 30 dB-Hz on draw 9317 for either grid. Full templates and standard
Rapid each recovered all 56 and verified the page. Searching five
residual frequencies from −8 through +8 Hz in the line trial did not
recover any extra page. Carrier error alone did not explain the loss
in this comparison.

### Shared and repeated spectral supports

The line search was extended to per-symbol and shared sets of mirrored
frequency pairs, plus a closed two-character cell repeated five times.
The shared set uses fewer distinct bins across the alphabet. At 32 pairs,
the individual 1,700 Hz set averaged 37.21% / 36.22%
of total RF energy for the two word lengths, while the shared set averaged
27.20% / 27.00%. These are raw line-energy fractions at exact word
boundaries, including common energy and components outside the stated IF
filter taper. They are not usable IF SNR. The union of selected signed bins
for the individual support contained 288–290 frequencies, despite selecting
32 mirrored pairs per template. Thus “32 pairs” is not a 64-bin total
receiver.

The [26-reply simulations at 29 dB-Hz](validation.md#coherent-groups-of-fsk-lines)
separate two questions. How much does combining both sides help the
1,700 Hz design, and does that design outperform the existing Rapid
format? Each entry counts correct byte winners out of 72 admitted
positions. A check mark means the ranking verified the page.

| Receiver and waveform | Draw 9419 | Draw 9539 |
| --- | ---: | ---: |
| 1,700 Hz, one mirrored pair per symbol | 13 | 10 |
| 1,700 Hz, 32 pairs, upper only | 58 | 51 |
| 1,700 Hz, 32 pairs, lower only | 52 | 44 |
| 1,700 Hz, 32 pairs, coherent both sides | 72 ✓ | 61 ✓ |
| 1,700 Hz, full byte waveform | 72 ✓ | 63 ✓ |
| Standard Rapid, [isolated matcher with clock recovery](validation.md#rapid-if-clock-recovery) | 71 ✓ | 63 ✓ |

Combining both sides verified the same message on two draws where
neither side verified alone. Standard Rapid succeeded on both draws.
On a different message
(`cq`, draw 10211), 32 pairs missed a page that 48, 64 and 96 pairs,
full templates and standard Rapid all recovered. The wider sets still
missed two cases with the repeated-cell alphabet. On draw 9689, that
alphabet verified with 32 pairs while the 1,700 Hz design acquired no
pilots. The integrated Rapid receiver also verified 9689. Even with a
shared pilot sequence, different data waveforms can change acquisition.
Neither experimental alphabet admitted pilots at 26 dB-Hz or on noise
alone. No displaced trial verified a page. These checks establish no
minimum pair count, sensitivity threshold or false-alarm rate.

## Why 53.76%, 5.58% and “32–48 pairs” are not a head-to-head result

Each figure has a different denominator or counts a different quantity.

* **53.76%** is the shaped mean line-projection power for Matrix Modem's
  16-position, 500 Hz transparent-FM schedule, measured on the settled
  portions of 64 ms keyed intervals through its modeled nonlinear FM relay.
  The optimized sine control on that grid gave 32.40%, a 2.20 dB difference
  in projected power. See the `16 × 31.25 Hz` row in the
  [Matrix 500 Hz schedule evidence](validation.md#compact-fm-d-in-a-22-khz-ssb-receiver).
* **5.580%** and **3.422%** are relaxed upper bounds on one specified signed
  line for a case-specific printable Bell 202 word at 1,200 Hz and 1,700 Hz.
  The word may change with each case. The relaxed bound also drops closure
  restrictions. They are not measured power from a fixed payload and not
  the same metric or relay geometry as 53.76%.
* The **32 / 48 / 64 / 96 mirrored-pair** values are receiver-support sizes
  in a later discrete Fourier/template experiment. They count candidate
  line pairs per template, not the total RF energy retained or a sensitivity
  requirement. A 32-pair per-symbol support expanded to 288–290 distinct
  signed frequency bins over the alphabet. Results differed by draw and
  could trail full-waveform scores.

The experiments did not reproduce Matrix Modem's single-sideband
concentration benefit through the tested regenerated APRS path. Dividing
these percentages would compare different signals and objectives. The
tested printable maps, inverse words, line supports and repeated cells did
not establish a repeatable gain over standard Rapid in verified pages.

## What the recorded Wide IF adds

Wide capture and narrow detection serve different purposes. After
[predicted Doppler correction](satellite-tunnel.md#wide-if-echoes-on-a-scheduled-sonate-2-send),
Wide IF leaves room for residual frequency error. The receiver can then
integrate a narrow component or match a full waveform at the estimated
center. Processing cannot recover components outside the captured band.

On the [Alamogordo recording](../_ref/satellites/SONATE-2/20270101-1105/receiver/spectrum.md),
the median dominant line in 28 retrospectively selected strong fields was
1,077.8 Hz above nominal IF. The median lower-minus-upper level was
+0.18 dB. The nominal +500 to +2,800 Hz aperture covered a median of
29.5% of the measured power in the two sidebands. The overlap includes
noise and cannot be converted directly to a sensitivity loss. The
recording alone cannot assign the displacement to the satellite, the
SDR oscillator or tuning latency.

In the [paired filter comparison](../_ref/satellites/SONATE-2/20270101-1105/receiver/matched.md#does-using-both-sidebands-help),
all three paths used the same full-band carrier estimate and known
alignment. At +12 dB added recording-relative noise, the two-sided input
gave 252 correct byte choices out of 312, versus 207 for upper and 199
for lower. The six noise draws reused 13 held-out fields. On the original
audio the respective counts were 48, 48 and 47 out of 52. This checks
the contribution of the second side on one Rapid recording. It cannot
establish a fixed 3 dB gain, independent acquisition, or the performance
of an alternative alphabet. See the [receiver evidence](satellite-tunnel-reception.md)
for complete replay and physical radio limits.

## Energy and receiver implications

For fixed duration, symbol rate, and unit-envelope RF, moving more energy
into a selected spectral line redistributes the same transmitted energy.
It does not increase total RF energy per bit. A line-focused design may
help a receiver that can exploit its predictable component or avoid
interfering/noisy bandwidth, but energy outside the selected support is
then unavailable to that detector. In the AWGN matched-known-waveform
limit, a unitary change of spectral representation cannot create
information. For an unknown message, phase, timing and relay state, the
relevant comparison is the full hypothesis receiver's probability of
verified page recovery at equal energy and rate, including false
acquisition controls and computation.

The [energy accounting](validation.md#rapid-wide-if-sensitivity-and-payload-energy)
illustrates why the denominator matters. With the 26-reply regenerated
`ab3pi` fixture at 27 dB-Hz, the same downlink gives −3.79 dB per serial
bit, 9.43–9.63 dB per bit within a protected byte, or 24.93 dB per
original text bit when charged for all repeated airtime. Those are
model Eᵦ/N₀ values. They exclude the uplink and silence. The text uses a
dictionary entry. The figures do not measure energy radiated by SONATE-2.

The gap to a receiver given the true channel also depends on the case.
With the production filters, a +2 Hz carrier residual and 22 dB-Hz,
independent, fine and known-parameter matching got 60, 69 and 81 of 96
lanes correct. At 28 dB-Hz all got 96. At zero offset and 22 dB-Hz
the independent fit led the fine fit 63 to 60. These synchronized tests
exclude acquisition and page verification. The known-parameter receiver
is a favorable reference without noise whitening, so the gap does not
give an attainable improvement in dB.

The measured codes illustrate a tradeoff. Concentrating
energy on a line can make candidate symbols overlap more in the dimensions
the line receiver ignores. A full template sees the entire regenerated
word. A small set of lines is attractive only if the saved computation or
noise/interference rejection outweighs the information it discards. The
reported Ryzen 5 PRO 5650U cost comparison was a bounded isolated scoring
measurement (2.27 ms line, 13.59 ms full inverse templates, and 3.75 ms for
three small comb budgets per four-lane interval). It excluded acquisition,
history and page recovery and did not establish a complete-service
advantage. The [standard Rapid fragment cache](validation.md#rapid-if-fragment-reuse)
illustrates the distinction. Reusing character groups preserved 4,320
winning decisions and sped up that retry by 2.8–2.9× in isolation.
The four full replays showed no overall speedup.

For an unverified page, the production Rapid receiver selects one timing
estimate per segment from independently checked pilot views. Its detailed
waveform search returns to the original complex samples. The
[receiver evidence](satellite-tunnel-reception.md) links the chronological
field observations and replay results to the
[unified implementation](satellite-tunnel.md#unified-rapid-if-search).
These offline replays involved no new transmissions.

## Re-entry criteria

Reopen payload shaping only with a concrete candidate and the downstream
relay path identified. A useful comparison needs the following checks.

1. Keep useful bits, page protection, information rate, transmission
   duration and average RF energy equal. Account explicitly for any pilot
   or framing overhead.
2. Generate the actual AX.25 packets and Bell 202 relay output with
   framing, stuffing, FCS, phase/state, realistic filter and timing. Do not
   compare the uplink waveform to the regenerated downlink.
3. Use matched noisy downlink inputs and seeds, including residual carrier,
   Doppler/rate error, unknown phase and timing, and include noise-only or
   displaced-message controls. Keep all acquisition and nuisance
   hypotheses that the GUI must search.
4. Compare standard Rapid, any alternate complete code/receiver, and a
   full regenerated-waveform reference using verified page recovery,
   false detections and receiver work. Separate a known-template oracle
   from the blind receiver result. Include the cost of obtaining any
   concentration-specific pilot.
5. Use independent messages/headers, launch states, deviations and relay
   conditions. Preserve cases where a format wins and loses. One page or
   one selected RF phase cannot establish a general sensitivity advantage.
6. Compare on the same hardware with equal worker, memory and real-time
   input budgets. Measure queue growth through acquisition, retries and
   pass boundaries. If cheaper spectral processing frees capacity for
   longer integration or a wider frequency and drift search, test that
   complete receiver too. Combining lines before a shared historical
   search remains a design possibility. The spectral trials did not run
   the Matrix Modem historical receiver or establish its capacity.

Only a repeatable complete-receiver gain, or a measured application
constraint that makes the full waveform receiver impractical, would justify
adding and supporting another wire format. Until then, standard Rapid stays
the compatible format and integrated Wide IF remains the receiver strategy.

## Reproducibility and related guidance

The maintained details and checks are linked from
[validation: Rapid regeneration and sideband concentration](validation.md#rapid-regeneration-and-sideband-concentration),
[validation: Rapid Wide IF sensitivity and payload energy](validation.md#rapid-wide-if-sensitivity-and-payload-energy),
[Satellite Tunnel operating contract](satellite-tunnel.md), and the
[test/build guide](building.md#satellite-tunnel). Related research and
capture provenance are preserved under
[`_ref/satellites/SONATE-2/`](../_ref/satellites/SONATE-2/), including the
[Alamogordo spectrum](../_ref/satellites/SONATE-2/20270101-1105/receiver/spectrum.md)
and [two-sided comparison](../_ref/satellites/SONATE-2/20270101-1105/receiver/matched.md).
The latter recordings document existing received signals. They cannot
retroactively measure any untransmitted alternative payload.

Run the native Tunnel group from the repository root.

```sh
./build.sh test tunnel
```

The group includes a short regression. To reproduce the separate studies,
see the [native diagnostic commands](building.md#satellite-tunnel) for
`test_tunnel_regenerated`. Use `--inverse` for the power bounds and fixed
words, `--inverse-edge` and `--comb-edge` for the weak draws, `--comb-sides`
for the one-sided controls, `--comb-wide` for larger supports and
`--comb-cost` for isolated timings.

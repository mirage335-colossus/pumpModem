# Satellite Tunnel waveform and payload findings

This note records the transmit-format experiments for Satellite Tunnel and
the conditions under which their results apply. The current decision is to
keep the standard Rapid payload and one integrated Wide IF receiver. The
alternative payloads described here are research fixtures. The GUI does not
offer them as wire formats. These results concern the scheduled SONATE-2
APRS relay. They cover the format studies through `e92661b3` and the
[unified Rapid receiver](validation.md#unified-rapid-if-acquisition) tested
on 1 January 2027.

## The relay determines which waveform survives

The relay type determines which signal the downlink receiver can match.

| Path | What crosses the relay | What the payload designer can shape |
| --- | --- | --- |
| Transparent FM voice repeater | The received audio/FM waveform is repeated, with relay filtering, gain and a new RF carrier | The continuous FM input waveform, including its tone phases |
| APRS packet digipeater | AX.25 is detected and checked, then the packet is sent as newly generated Bell 202 audio and newly modulated RF | Packet bits, which determine the regenerated audio after framing, bit stuffing and modulation |

Matrix Modem's asymmetric FM shaping belongs to the first case. It
intentionally drives phase-coherent energy toward one sideband through a
transparent FM voice path. An APRS digipeater discards the incoming RF
sidebands and carrier phase when it recovers the packet.
It re-creates Bell 202 from decoded packet bits. Therefore, an uplink tone
concentration result cannot be carried over as a downlink result. On the
second path, only a demonstrated property of the *regenerated* RF waveform
can support a claim about receiver sensitivity.

For the same reason, the receiver comparison is made at the regenerated
downlink IF and keeps carrier uncertainty and acquisition in scope. A
transmitter may know the packet it sent, but the receiving site does not
know the repeater's post-decode RF phase, exact carrier, filtering or
frequency error. A tone score with oracle symbol timing or oracle phase is
not an acquisition result. Other satellites must be classified from their
actual packet and RF relay path. These experiments do not establish that
all APRS digipeaters re-modulate identically, nor that an APRS satellite
offers a transparent FM path.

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
separation. In blind scheduled-IF trials, map-dependent outcomes depended
on acquisition. One map gained a success in one small draw, but other
maps tied or lost. The fixture count was too small to infer a sensitivity
threshold. This did not justify changing the transmitted alphabet.

### Inverse-designed printable FSK words

The next search kept the pilot and protected-byte positions, but mapped
each protected byte to two 16-way printable symbols. The candidate word
lengths (10 or 11 characters) preserve the 96-character duration, but the
data alphabet is **not compatible with standard Rapid**. AX.25 framing,
stuffing, FCS and FM regeneration were included in the RF checks.

An analytic directional bound for a *per-case chosen word* estimated the
maximum mean power projected onto one specified signed frequency line at
5.580% for a 1,200 Hz center and 3.422% for 1,700 Hz, under the documented
nominal Bell 202 integrator assumptions. Those are upper bounds after
relaxing word-closure restrictions, not achieved powers of one deployable
codebook and not a receiver sensitivity gain. The corresponding closed
word bounds were 5.192% and 3.257%. A deployable codebook must use the same
word for each symbol across unknown launch phases and entering states.
Its measured paired-line powers were smaller. See the table and assumptions
under [Inverse synthesis of printable FSK words](validation.md#inverse-synthesis-of-printable-fsk-words).

The fixed-word receiver trials then compared line-only scores, coherent
paired lines and full waveform templates against standard Rapid. Full
templates generally retained more useful information and verified pages in
draws where narrow-line methods did not. In the separate 26-reply, 29 dB-Hz
tests, the paired 1,700 Hz line score recovered 13 and 10 correct byte
winners in two draws and verified neither page. The full-byte template
recovered 72 and 63 and verified both, as did standard Rapid. Adding 48,
64 or 96 pairs repaired some weak cases, but still missed other draws that
full templates or standard Rapid passed. Even a high count of individually
correct bytes did not guarantee an eligible protected-page prefix. A
frequency-line fraction is not by itself the coded-message success
criterion.

### Shared and repeated spectral supports

The line search was extended to per-symbol and shared sets of mirrored
frequency pairs, plus a closed two-character cell repeated five times.
The shared support is cheaper to prepare, but it leaves less symbol-specific
energy. At 32 pairs, the individual 1,700 Hz set averaged 37.21% / 36.22%
of total RF energy for the two word lengths, while the shared set averaged
27.20% / 27.00%. These are raw line-energy fractions at exact word
boundaries, including common energy and components outside the stated IF
filter taper. They are not usable IF SNR. The union of selected signed bins
for the individual support contained 288–290 frequencies, despite selecting
32 mirrored pairs per template. Thus “32 pairs” is not a 64-bin total
receiver.

The broader support did not make line scores a superior practical receiver.
At 30 dB-Hz on one draw, 32 pairs and full-byte templates verified while a
smaller set did not. On other draws, 48–96 pairs sometimes recovered a page,
but sometimes failed where full-byte templates or standard Rapid passed.
Repeated cells also changed timing-pilot fit from draw to draw. These
negative and conditional outcomes are retained in the validation tables.
They preclude claiming a universal winner or a reliable sensitivity
threshold from the few simulated pages.

## Why 53.76%, 5.58% and “32–48 pairs” are not a head-to-head result

Each figure has a different denominator or counts a different quantity.

* **53.76%** is the shaped mean line-projection power for Matrix Modem's
  16-position, 500 Hz transparent-FM schedule, measured on settled 64 ms
  keyed intervals through its modeled nonlinear FM relay. Its comparison
  and coherent-power definition are in
  [Matrix 500 Hz schedule evidence](validation.md#compact-fm-d-in-a-22-khz-ssb-receiver)
  (look for the `16 × 31.25 Hz` row). It is not an APRS payload result.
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

The experiments did not reproduce
Matrix Modem's single-sideband concentration benefit through the tested
regenerated APRS path. Dividing these percentages would compare different
signals and objectives. The tested printable maps, inverse words, line supports and
repeated cells did not establish an unambiguous complete-receiver gain
over standard Rapid.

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
advantage. The decision turns on complete page recovery under realistic uncertainty.

The production receiver keeps the existing Rapid alphabet and selects
one timing estimate per segment from independently gated pilot views.
Fitting the known pilot helps order tentative character decisions. All
payload matching returns to the original complex samples. The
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

Use the current [testing stages](building.md#testing-stages) for the exact
group members and prerequisites. The native comparison test is useful to
reproduce the simulation evidence. It is not a qualification of an
alternative GUI-selectable format or real satellite path.

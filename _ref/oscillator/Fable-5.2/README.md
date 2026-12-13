# Oscillator frequency slew: research pass (Fable-5.2)

12 December 2026 · Literature research (eleven evidence reviews), two
theoretical calculations, two data checks · research only: no modem code and no
planner value was changed

This pass asks how fast the frequency of each reference class the Matrix Modem
plans for can change under real conditions, from moderate to worst case, as a
basis for the default or suggested slew rate behind the modem's search
boundaries. The classes are the planner's own: free-running crystal, CB SSB and
ATS Mini class receivers, the IC-7100 class of TCXO transceiver, and
GPS-disciplined XO, TCXO and OCXO references.

The pass was run independently. A parallel pass in
[`../Sol-6.2/`](../Sol-6.2/README.md) was being written on the same evening
and was deliberately not read, so agreement between the two is independent
corroboration and disagreement is worth a look. The directory name records
provenance.

Read each figure with its evidence label. Most measured figures come from a
single unit, several classes and conditions have no measurement at all, and
nothing here has been tested in a receiver.

## Notes

| Note | Question | Evidence |
| --- | --- | --- |
| [Mechanisms](10-mechanisms-how-frequency-moves.md) | What makes a quartz, MEMS or ceramic reference change frequency, how fast, and which motions are not smooth? | Physics and recent-literature reviews; theoretical [thermal-slew model](../../../_appraisal/oscillator/Fable-5.2/thermal-slew/README.md) |
| [Environments and temperature rates](20-environments-and-temperature-rates.md) | How fast does temperature change at the oscillator under HVAC, neighbouring equipment, airflow, sun and cloud, vehicles, shade, and what does humidity do? | Environments review, with parts of the physics and standards reviews |
| [Free-running crystals and low-cost radios](30-free-running-crystals-and-low-cost-radios.md) | What do computer, audio and SDR clocks and plain-crystal radios do, measured? | Two class reviews, the radio-trace review, the [WSPR census](../../../_appraisal/oscillator/Fable-5.2/wspr-drift/README.md), the [clock-pair run](../../../_appraisal/oscillator/Fable-5.2/host-clock-pair/README.md) |
| [TCXO transceivers](31-tcxo-transceivers.md) | What does an IC-7100 class radio do when settled, warming, transmitting and cooling? | TCXO transceiver review, radio-trace review, datasheets from the standards review |
| [GPS-disciplined references](32-gps-disciplined-references.md) | How far and how fast does a locked reference move, and does a ±0.1 ppb pairwise envelope hold? | Two GPSDO reviews; loop cases of the thermal-slew model |
| [Statistics, standards and search practice](40-statistics-standards-and-search-practice.md) | What do stability statistics say about a largest rate, what do standards and other systems assume, and how do other weak-signal systems search drift? | Statistics and standards reviews |
| [Allowances against the evidence](50-allowances-against-the-evidence.md) | Does each current planner allowance hold, and what range would the evidence put in each cell? | All of the above; [arithmetic](../../../_appraisal/oscillator/Fable-5.2/literature-checks/allowance_conversions.py) |
| [Possible implementations](60-possible-implementations.md) | What forms could a default take, and what could go wrong with each? | Options only; theoretical [chord-bound calculation](../../../_appraisal/oscillator/Fable-5.2/excursion-mask/README.md) |

Code, data and test documentation are indexed in the
[appraisal directory](../../../_appraisal/oscillator/Fable-5.2/README.md),
including a [measurement protocol](../../../_appraisal/oscillator/Fable-5.2/measurement-protocol.md)
for the bench work the literature cannot replace.

## Evidence reviews

Written by delegated research agents and kept in full, each with its own source
list, evidence labels, verification marks and list of sources it could not
open.

- [Quartz thermal physics](reviews/review-quartz-thermal-physics.md): static
  and dynamic frequency–temperature behaviour, time constants, non-thermal
  mechanisms, compensated and ovenised parts, test definitions
- [Thermal environments](reviews/review-thermal-environments.md): rooms,
  equipment rooms, inside computers and radios, vehicles, outdoors, test
  ramps, humidity and pressure
- [Free-running computer and audio clocks](reviews/review-free-running-computer-audio-clocks.md)
- [Low-cost SSB radio references](reviews/review-low-cost-ssb-radio-references.md):
  CB SSB radios, ATS-type receivers and analogues
- [TCXO amateur transceivers](reviews/review-tcxo-amateur-transceivers.md)
- [GPSDO locked behaviour](reviews/review-gpsdo-locked-behaviour.md)
- [Stability statistics and drift search](reviews/review-stability-statistics-and-drift-search.md)
- [Standards and system drift requirements](reviews/review-standards-and-system-drift-requirements.md)

A second round closed three gaps the first left:

- [Recent literature on thermal dynamics and device drift](reviews/review-recent-literature-thermal-dynamics-and-device-drift.md), 2018–2026
- [Radio frequency-against-time traces](reviews/review-radio-frequency-time-traces.md)
- [GPSDO TCXO and XO pairs, and behaviour under temperature](reviews/review-gpsdo-tcxo-xo-pairs-and-thermal.md)

## Findings

Labels: **measured** (a real unit against a stated reference), **derived**
(a slope multiplied by a temperature rate, or a change over an assumed
duration), **modelled** (the theoretical thermal model), **standard**.

1. **Slew is slope times temperature rate, and both span decades.** An AT-cut
   crystal's local slope runs from about 0.05 to 2 ppm/°C and is barely
   constrained by its tolerance. Near room temperature four measured sets
   give 0.1–0.3 ppm/°C; 0.6–0.8 ppm/°C was measured on two units of one
   commodity lot, on one CB radio between 0 and 30 °C and on one PC, and up
   to 1.15 ppm/°C appears at the ends of the industrial temperature range.
   Temperature at the oscillator changes at 0.02 to 30 °C/min across the
   conditions considered. The product spans about 0.02 to several hundred
   ppb/s for one crystal. A table keyed by tolerance cannot predict it.
   (measured slopes; derived product)
2. **Temperature rates fall into three regimes** (a review inference from air
   measurements, specifications and one patent budget, carried to the
   oscillator through a lag): stationary indoor use, up to about
   0.1 °C/min typically and 0.5 °C/min as an envelope; vehicles and outdoor
   use, 0.3–2 °C/min for tens of minutes with brief events of 2–5 °C/min;
   and a reference heated by its own transmitter or processor, which is set
   by layout and can exceed 10 °C/min. Enclosures do not attenuate a
   sustained ramp.
3. **For a radio, its own transmitter matters more than the room.** A
   ±0.5 ppm-class transceiver (reference oscillator not identified) keyed
   continuously at 10 W moved 1.6 ppb/s over 30 s and 203 ppb in five
   minutes; another, whose reference is an uncompensated VCXO, moved about ±1 ppb/s over 15 s at each fan transition, with a
   1.85 ppb step at fan start. An SDR transceiver board read 11 ppb/s ten
   seconds after key-up and still 2 ppb/s three minutes later (readings off
   a rate plot). Settled and receiving, the ±0.5 ppm class moves
   0.002–0.02 ppb/s. Plain-crystal HF kits move 1.3–4.4 ppb/s per
   transmission (anecdotes and a maker's figure; one 35-minute secant of
   2.0), and a crystal beside a small transmitter stage 22–87 ppb/s in the
   first two seconds (a vendor's bench curves, read second-hand); two
   patents illustrate about 125–150 ppb/s in the first second at about
   22 dBm. Self-heating without a transmitter is also fast: small
   microcontroller boards moved 14–19 ppb/s averaged over five minutes, and
   a canned oscillator switched on cold at least 37 ppb/s over ten seconds.
4. **The planner's three tiers fit what they name for boxed, warm, receiving
   equipment, and miss transmit heating, warm-up, steep crystals and steps.**
   Cell-by-cell readings and candidate ranges are in the
   [allowances note](50-allowances-against-the-evidence.md).
5. **No direct measurement exists for several named cases.** Three rounds of
   searching found no frequency-against-time trace for any CB SSB radio or
   ATS-type receiver. Owners report cold-to-warm drifts of 100–400 Hz at
   27 MHz as normal, and the one time-bounded report (600 Hz in 15–20
   minutes) averages 18–25 ppb/s for one radio. Si4732-type receivers show
   synthesis steps of about 200 Hz and retune changes of 13.5 ppm, which are
   not slews. Nothing was found for any reference through a vehicle's sun and
   air-conditioning cycle at better than daily resolution, under sun and
   cloud at second resolution, in shade, or under changing humidity. For a
   disciplined TCXO or XO under temperature change there is one TCXO module
   with its air shield removed (lock state not stated) and one coarsely
   counter-disciplined TCVCXO in a chamber, and no pair.
6. **A locked GPS-disciplined pair is limited by noise and steps over
   seconds, and its "rate" depends on the averaging time.** A ±0.1 ppb
   pairwise envelope at 1–10 s is supported for long-loop OCXO or rubidium
   units in a quiet room (pair peaks 0.017–0.09 ppb) and fails for
   crude-loop or factory-default OCXO units (one pair peaked at 1.36 ppb). For
   the one TCXO-class pair with data, 24 % of one-second averages, 0.8 % of
   ten-second averages and no 100-second averages fell outside it; its rate
   of change is 27 times the declared steady rate at one-second resolution
   and inside it from about 30 s. Receiver-synthesised outputs scatter by
   0.2–5 ppb at 1 s. One unshielded TCXO unit moved 6.5 ppb in about 5 s when
   its air shield was removed. (measured: one pair for an hour, single units
   for two days, co-located)
7. **Loop type decides whether a temperature ramp shows.** A phase-locked
   discipline loop removes a steady ramp and passes only changes of ramp
   rate; a frequency-locked loop leaves a standing error equal to the ramp
   rate times its time constant. (theory; checked analytically in the model)
8. **Rates depend on the window.** Measured secants run from about 0.1 ppb/s
   over hours to tens of ppb/s over two seconds. Drift driven by ambient
   temperature holds its rate from 1 s to roughly 100 s and then flattens. As
   an excursion bound a single rate is therefore fair up to about 100 s; as a
   bound on departure from a straight line it overstates 10 s words by 3 to
   139 times and 1000 s words by 1.6 to 15 times in the cases calculated.
   Self-heating onsets are front-loaded instead: the two measured ones are
   about 2.5 times faster in their first 10–20 s than later (one SDR board,
   one oscillator at room temperature), and 25 times or more at that
   oscillator's cold extreme. (measured pattern;
   modelled factor)
9. **Motion is not always continuous.** Steps of about 2 ppb (fan start;
   one anecdotal compensation step) and 50–140 ppb (one TCXO's digital
   compensation, read from a plot), micro-jumps of 10 ppb typically and up
   to 300 ppb (secondary and patent figures), and activity dips of 0.5–3 ppm are
   documented, and a TCXO's heating and cooling branches differ by 0.5–0.9 ppm.
   No rate limit represents them. (single-unit measurements, anecdote,
   patent and manufacturer literature)
10. **Standards almost never specify a rate of frequency change for a crystal
    product.** Where systems state one, it is a design assumption: 2.78 ppb/s
    for the MPEG-2 system clock, 22–35 ppb/s limits in one LPWAN family,
    25 ppb/s transmitting and 10 ppb/s idle in the cellular-IoT study model,
    1 ppm/s as an industrial-network local-clock limit, 30 ppb/s as one
    GNSS receiver family's documented steering limit (a 3 ppb/s figure for
    another receiver comes from a secondary source only). WSPR's decoder searches ±4 Hz over 110.6 s
    (about ±4.5 Hz with its half-step refinement), which is 2.6 to 2.9 ppb/s
    at 14 MHz. (standard and documentation)
11. **A stability curve cannot supply a worst-case rate.** An Allan deviation
    is an average over a run. It does not bound the largest change, and
    published curves for these classes come from quiet conditions. Other
    weak-signal systems search drift as an explicit hypothesis or track it;
    few declare a hard bound. (statistics review)
12. **Public WSPR reports show the population.** Over four weeks, 9.3 % of
    14 MHz transmissions drifted at least 0.48 ppb/s on the transmitter side
    and 0.68 % at least 2.4 ppb/s, while 98.8 % of receive intervals stayed
    below 0.48 ppb/s. About 59 % of transmitting station-weeks never
    reported drift of 0.48 ppb/s or more and about 5 % reported it on nearly
    every transmission. The data are
    censored above the decoder's search limit and self-selected. (measured,
    community data)
13. **One laptop contradicts the "steady room" picture for a machine under
    changing load.** Its real-time-clock crystal and system crystal moved
    apart during three hours of ordinary use at up to 66 ppb/s over 60 s
    windows and 26 ppb/s over 300 s (139 over 30 s), against at most
    1.8 ppb/s in the literature for PC load changes. The likely cause
    is the tuning-fork crystal of the real-time clock; the measurement cannot
    separate the two. (measured, one machine)
14. **Humidity is unresolved and probably second-order.** The one quantified
    effect is about 0.33–0.35 ppb over about three days on one
    high-performance oscillator.
    Nothing was found for ordinary oscillators on circuit boards or for
    condensation. (measured, one unit)

## What this pass does not establish

- **Typical behaviour of any class.** Unit-to-unit spread of slew is unknown
  for every class. Nearly every measured figure is one unit.
- **Pairwise behaviour.** Pair figures are sums of single-unit figures, which
  is pessimistic for co-located stations and untested for separated ones.
- **Short windows.** Almost no published measurement resolves 1–10 s on a
  free-running reference. The case for smoothness there is physical.
- **What the receiver can afford.** No receiver experiment was run, and no
  default is recommended for adoption. The candidate ranges are ranges of
  evidence.
- **Completeness of the literature search.** The first-round research agents
  exhausted their shared web-search allowance part of the way through, and
  several publishers and forums refused automated access. The second round
  searched again (one review ran about fifty searches; another stopped on
  diminishing returns after an API refused further queries). Each review
  lists what it could not open. A source not found is not evidence that none
  exists.

## How the pass was done

- Eight research agents each reviewed one area and wrote a review with
  evidence labels; three more closed the gaps the first round left. Synthesis
  notes were then written from the reviews, with every figure traced to a
  review and a source link.
- Every DOI and arXiv identifier cited was checked against Crossref, the DOI
  handle service or arXiv by
  [`verify_identifiers.py`](../../../_appraisal/oscillator/Fable-5.2/literature-checks/verify_identifiers.py);
  the [output](../../../_appraisal/oscillator/Fable-5.2/literature-checks/verify_identifiers.out.txt)
  lists each registered title beside the files that cite it. On the final run
  157 distinct identifiers were found: 113 resolved in Crossref, 36 on arXiv
  and 7 through the DOI handle service only (six arXiv DOIs and one ETH
  report). One did not resolve: 10.1109/58.294096, which the recent-literature
  review records as its own guess at the DOI of a 1994 paper cited second-hand
  and does not use as evidence. Existence of an identifier does not prove a
  citation describes the paper correctly.
- Each review's arithmetic is reproduced by a script in
  [`literature-checks/`](../../../_appraisal/oscillator/Fable-5.2/literature-checks/).
- Theoretical calculations are labelled as such, with their assumptions, and
  are not measurements of any device.

## Open questions

1. What do a CB SSB radio and an ATS-type receiver actually do through cold
   start, SSB-duty transmission and a slow temperature ramp?
2. What does a TCXO transceiver do when keyed for the modem's own word lengths
   at its usual power?
3. What does any of these references do in a vehicle?
4. What is the distribution, not the single worst figure, of slew for a class
   over many units and days? Without it a default cannot be set to a stated
   coverage.
5. How do two disciplined references at separate sites compare over 1–100 s?
6. How often do steps occur in each class?
7. Does a description by excursion against window, by curvature, or by a
   tracked state serve the receiver better than a rate? The
   [implementations note](60-possible-implementations.md) lists options and
   does not choose.

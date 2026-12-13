# Oscillator slew: calculations, data checks and test documentation (Fable-5.2)

12 December 2026 · Code, data and test documentation for the oscillator-slew
research pass. The findings and their sources are in the
[research notes](../../../_ref/oscillator/Fable-5.2/README.md); this directory
holds what those notes were checked against and what a later measurement
campaign would run.

Everything here uses the Python standard library only (run with `python3 -I`).
Nothing here is part of the modem, and nothing here changes it.

## Contents

| Directory or file | Kind | What it is | Status |
| --- | --- | --- | --- |
| [`thermal-slew/`](thermal-slew/README.md) | Theoretical calculation | Frequency trajectory of a crystal, TCXO, OCXO or disciplined reference under eighteen temperature disturbances; rate and excursion over windows of 1–1000 s | Run; 13 analytic checks pass |
| [`excursion-mask/`](excursion-mask/README.md) | Theoretical calculation | How far a carrier can depart from a straight-line hypothesis under a rate limit, an excursion mask or a curvature limit | Run; inequality checked on 12 trajectories |
| [`wspr-drift/`](wspr-drift/README.md) | Measurement data (public network) | Census of the drift field in 175.66 million WSPR spots from four weeks of 2026, separating transmitter-side from receiver-side drift | Run |
| [`host-clock-pair/`](host-clock-pair/README.md) | Measurement (one laptop) | The real-time-clock crystal timed against the system crystal for three hours (3.00 h analysed), with temperatures | Run on one machine |
| [`literature-checks/`](literature-checks/) | Arithmetic and verification | One script and one output per evidence review, reproducing every derived figure in that review; and the identifier check for all cited DOIs and arXiv numbers | Run |
| [`measurement-protocol.md`](measurement-protocol.md) | Test documentation | How to measure excursion against window on real equipment for each reference class and disturbance | Written; not run, except set-ups A and G |

## How the pieces relate

- The evidence reviews supply slopes, temperature rates and measured drift
  figures. Each review's derived numbers are reproduced by its script in
  `literature-checks/`.
- `thermal-slew/` combines the slopes and temperature rates into rates and
  excursions for one reference, as a theoretical scale against which the
  planner's allowances and the few measurements can be placed.
- `excursion-mask/` takes trajectories from that model and works out what
  three forms of declaration would let a receiver assume.
- `wspr-drift/` and `host-clock-pair/` are the two checks against real data
  that could be made without laboratory equipment. They disagree usefully with
  parts of the literature and are discussed in the research notes.
- `measurement-protocol.md` lists the measurements that would settle what the
  literature leaves open.

## Labels

Each README states whether its content is theoretical, a measurement, or
documentation, and lists its assumptions and limits. Theoretical results are
not measurements of any device. The two data checks are each narrow: one
network's self-selected stations over 110 s windows, and one laptop on one
evening.

## Outside services used

| Service | Used for | Terms noted |
| --- | --- | --- |
| wspr.live database | The WSPR census queries | Free for research provided results are freely accessible and use is non-commercial; see [`wspr-drift/README.md`](wspr-drift/README.md) |
| Crossref, doi.org, arXiv | Checking cited identifiers | Only the identifiers were sent |

No account, key or personal detail was sent to any service.

# Evidence reviews

27 December 2026 · Opus 5.6 · each written by a separate research agent under the
[shared brief](research-brief.md). They hold the sources, the reading status of
each source and the conditions on each figure. The numbered notes summarise them

| Review | Scope |
|---|---|
| [Natural noise and signals](review-natural-noise-and-signals.md) | Lightning, magnetospheric and auroral signals, Sun, static |
| [Man-made emissions](review-man-made-emissions.md) | Lighting, supplies, solar, chargers, power lines, wired data, computers |
| [Receiver spurs and distortion](review-receiver-spurs-and-distortion.md) | Birdies, gain control, codec, overload, relays, radio controls |
| [Repository and other signals](review-repository-and-other-signals.md) | What the code does today, field records, other users' modes |
| [Narrowband suppression](review-narrowband-suppression.md) | Excision, notches, whitening, subtraction, persistence |
| [Robust detection](review-robust-detection.md) | Combining rules, limiting, false alarms, impossibility |
| [Low precision and interference](review-low-precision-and-interference.md) | Number formats, scaling, order of operations |
| [Fielded automatic mitigation](review-fielded-automatic-mitigation.md) | Radio astronomy, SETI, gravitational waves, amateur software |

Scripts and outputs are in [scripts/](scripts/).

## Read with care

- **The brief contains errors**, listed in
  [note 10](../10-the-problem-and-the-present-receiver.md#corrections-to-this-passs-own-brief).
  Several reviews found them independently.
- **The reviews were written before the native measurements finished.** Where
  they call the effect of `SatelliteFloor` on JO-97 untested, or the phase
  stability of the lines unknown, [note 50](../50-field-evidence.md) now has
  results.
- **Two reviews call the JO-97 line different things.** One treats it as steady,
  another as tens of hertz wide. Note 50 measures it: steady on average, and wide.
- Search budgets were limited, so absence of a source means "not found here".

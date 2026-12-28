# Natural noise and natural signals

27 December 2026 · research note · Opus 5.6 · summary of the
[evidence review](reviews/review-natural-noise-and-signals.md), which holds the
sources, how each was read, and the conditions on every figure

## The short answer

**Most natural interference is not a line.** In a passband of a few kilohertz
it takes three forms, and each needs a different treatment:

| Form | Natural examples | What a filter can do |
|---|---|---|
| **Pulse**: all frequencies at once, shorter than a look | Lightning on every band; auroral MF bursts; corona | Remove it in time, before any transform |
| **Floor change**: all frequencies rise together, for 0.1 s to hours | The galaxy; the Sun; distant storms added together | Almost nothing. Scale correctly and accept the loss |
| **Line or glide**: one frequency, or a slanted track | Magnetospheric lines; auroral roar; tweeks; chorus | Remove it in frequency, if it outlasts a tone |

No natural source found here explains the steady JO-97 line. Every natural VHF
emission found was at least tens of kilohertz wide or lasted only seconds.

## Lightning is far from Gaussian, and it comes in groups

In 3 kHz the peaks of atmospheric noise stand far above its middle value
`[derived from the CCIR model]`:

| Condition | Exceeded 1% of the time | 0.01% |
|---|---:|---:|
| Gaussian noise | 8 dB over the median | 11 dB |
| 10 MHz | 23 dB | 37 dB |
| 1 MHz, summer night | 26 dB | 42 dB |
| 1 MHz, summer afternoon | 30 dB | 48 dB |

These maps leave out local thunderstorms, so they are not the worst case. With
a storm about 100 km away, clipping lowered the effective noise at 3 kHz by 19
to 26 dB at one Norwegian site.

**Pulses cluster.** At 26 kHz, one polar site had groups of 8 to 11 pulses
lasting about a second. With those rates, 33 to 75% of all 32 ms looks contain
a pulse, counting pulses from 20 down to 5 times the mean envelope `[modelled]`. Three things follow:

- Discarding whole looks throws away too much. Each pulse lasts about a
  millisecond, so removing it **before** the transform costs far less.
- Damage varies much more from word to word than independent pulses would
  suggest. In that model the variance of the count in 5 s was 11 to 18 times that
  of independent pulses, so its spread was 3 to 4 times larger.
- A mean is a poor estimate of the floor. One burst under 2 s long raised a
  two-minute average by 5 to 30 dB at Malta, in a band below 350 Hz.

Narrowing the band hides pulses without removing them. Going from 2.8 kHz to
one 31 Hz bin lowers a pulse by 19.5 dB relative to the noise, and stretches it
from 0.4 ms to a whole look `[derived]`.

## Natural signals that look like lines

| Signal | Where | Width | Behaviour | Risk |
|---|---|---|---|---|
| Magnetospheric lines | 1 to 4 kHz, high latitude | 5 to 10 Hz, some 20 to 30 Hz | About 30 min; drift up to 40 Hz/min; grow by 10 dB in 50 to 100 s | Behaves like a birdie. The same treatment works |
| Auroral roar | 2.6 to 3.0 and 4.0 to 4.5 MHz, high latitude | At most 6 Hz | Tens of ms to tens of s; several at once, about 200 Hz apart. Some are stationary; others slide at up to 800 kHz/s | The stationary ones **resemble M-ary FSK** |
| Tweek tails | 1.7 to 1.8 kHz and multiples, night | Narrow | 15 to 60 ms at nearly one frequency | One look can resemble a wanted tone |
| Chorus and triggered emissions | Below 9 kHz | Under about 100 Hz | Glides at 0.15 to 4 kHz/s | Near 1 kHz/s it stays about one look per bin, as a hopped tone does |
| Whistlers | Below 9 kHz | A falling trace | Several kHz/s | Crosses a bin in milliseconds |

**A single look cannot tell these from a wanted tone.** Behaviour over many tones
or the keyed schedule can. On holds of many seconds, width may help too: a wanted
tone is then far narrower than a natural line of 5 Hz or more, unless the path
itself spreads it.

## The Sun, the galaxy and static

- **Galaxy.** Flat, slow and close to Gaussian. Nothing to filter.
- **Sun.** Nothing found was narrower than about 20 kHz, so in a voice channel
  the Sun raises the whole floor. With assumed system temperatures and the Sun
  in the beam of a 12 dBi antenna, 1,000 solar flux units add 13 dB at 145 MHz
  and 8 dB at 435 MHz `[derived]`. Bursts can switch this on and off within
  fractions of a second. **No filter recovers that loss.**
- **Precipitation static.** Dry snow, dust or a nearby storm can charge an
  antenna. Sparks give crashes; corona gives a squeal whose pitch moves. A
  squeal is really a train of pulses that looks like a comb of sliding lines,
  so it could defeat both a pulse rule and a steady-line rule. No measured level
  or pulse rate was found for a ground antenna.

## From moderate to worst

| Phenomenon | Moderate | Severe | Worst found |
|---|---|---|---|
| Lightning at HF | Rms 6 dB over mean envelope, 10 MHz | 7 to 11 dB, 1 MHz summer | Local storm, not measured at HF |
| Lightning near 3 kHz | Clipping gains 3 to 7 dB | 10 dB | 19 to 26 dB, storm within about 100 km |
| Magnetospheric lines | Absent below high latitudes | 7% of minutes at Halley | Several lines less than 100 Hz apart for 30 min |
| Aurora, 1.3 to 4.5 MHz | Absent at middle latitudes | On and off for an hour | Bursts 35 dB above the noise |
| Sun, 145 MHz, 12 dBi | 2 dB | 13 dB | 33 dB, from second-hand counts of about two such events a decade at any frequency |

## What is weak in this evidence

- The best pulse timing comes from one site, one month and 26 kHz. The one
  study with HF timing in a 4 kHz voice bandwidth (Espeland and Spaulding,
  1970) was not available. It is the most useful missing document.
- Several properties of magnetospheric lines, chorus and Jupiter's bursts come
  from abstracts or search extracts. The review marks each one.
- No recording in this repository was shown to be harmed by natural noise. The
  [archived VHF and UHF recordings](50-field-evidence.md) are close to Gaussian
  apart from lines.

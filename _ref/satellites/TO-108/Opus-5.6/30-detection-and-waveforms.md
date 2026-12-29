# Detection and waveforms through a chopped relay

**Use tones to find out whether the relay works, and MFSK only afterward.** For
the same power and time, both deliver the same energy. A plain tone needs far
less searching, and a waterfall shows its timing directly.

## Energy needed to see a tone

Calculated for 90% detection and a 0.1% false alarm chance over a 50 kHz search,
in white noise with a steady signal ([method](calc/link_and_detection.py)).

| Observation while the relay is open | Needed C/N₀ |
|---|---:|
| One 0.5 s tone | 17 dB-Hz |
| One 2 s tone | 11 dB-Hz |
| Five 0.5 s tones, powers added | 11 dB-Hz |
| 60 s, added in 0.5 s pieces | 2 dB-Hz |
| 60 s, added in 2 s pieces | 0 dB-Hz |

Compare the [healthy-relay estimate](20-propagation-and-situations.md#link-estimate-for-a-healthy-relay)
of 20–43 dB-Hz above 10°. A 0.5 s tone has 3–26 dB in hand before antenna,
fading and search losses. Longer sums help only if the frequency is steady.

This follows standard theory. The best detector for a tone of unknown frequency
and phase is the peak of its spectrum ([Rife and Boorstyn 1974][rife]). When the
signal's form is unknown, summed energy is used at some cost ([Urkowitz 1967][urk]).
Searches for drifting narrow signals add power along sloped tracks. They lose
sensitivity when drift crosses several bins in one step ([Breakthrough
Listen][bl]).

## The sweep changes the best tone length

If the relay sweeps at rate *r*, a tone stays in one frequency bin only while
*rT* is below about *1/T*. The useful length is about *1/√r*.

| Sweep rate | Longest useful tone | Where it might apply |
|---:|---:|---|
| 1 Hz/s | 1 s | Good Doppler correction, steady relay |
| 100 Hz/s | 0.1 s | Uncorrected uplink near the peak |
| 1,000 Hz/s | 0.03 s | The 145.890 MHz carrier after a restart |

Transmit longer tones anyway, and let the receiver try several analysis lengths
and sweep rates. That keeps both cases open.

**Implication for MFSK.** The earlier attempts used 64 ms tones with 62.5 Hz
spacing. At 1 kHz/s, each tone would move 64 Hz, a whole tone spacing. If the
relay does sweep like this, that format would fail even while the relay is open.
Whether it does is unknown.

## Interruptions

Splitting energy over many separated pieces is well supported against fading and
interference that affects part of the signal ([Viterbi and Jacobs 1975][vj]).
It assumes that enough pieces survive. Two cases differ sharply:

- **Many openings per message.** Interleaving works. The loss is close to the
  duty factor: 5.4 dB at 2 s in 7 s, 4.8 dB at 7 s in 21 s, and 9.3 dB at 10 s
  in 85 s.
- **One or two openings per message.** Interleaving over the full length spreads
  the word outside the opening. A short word repeated continuously is better,
  because one complete copy can fit inside an opening.

For an opening of length *D*, a word of length *W* repeated back to back is
guaranteed one complete copy only if **D ≥ 2W**. An 8 s opening needs words of
4 s or less.

| Relay pattern | Fits a 13-minute pass | Better word style |
|---|---:|---|
| 2 s in 7 s (2020) | About 110 openings | Interleave over several cycles |
| 5–9 s in 21 s (2024) | About 36 openings | Words of 2–4 s, repeated; add copies across openings |
| 5–20 s in about 85 s (December 2026 lead) | About 6–9 openings | Words of 2–4 s, repeated all pass |

The receiver can still add matching copies together across openings. That keeps
the long-message sensitivity without needing a long opening.

**High sensitivity does not rescue a closed relay.** Lower rates and more copies
help only while something is being relayed.

## Mixing tones and MFSK

Time given to tones is lost to MFSK. Half and half costs each 3 dB. That is
affordable by the estimate above, but it also doubles the repeat time, which is
the real cost. Transmitting both at once divides the power and loads the relay
with intermodulation products. Alternating is cleaner.

## Uncertain points

- The calculations assume white noise and a steady level. Web receivers add
  automatic gain, compression, gaps and 0.2–2 s of delay.
- The search size grows with every sweep rate tried. Expect 1–2 dB more than the
  table for a broad search.
- No experiment here tested any of these waveforms through TO-108.

[rife]: https://doi.org/10.1109/TIT.1974.1055282
[urk]: https://doi.org/10.1109/PROC.1967.5573
[bl]: https://arxiv.org/pdf/1709.03491
[vj]: https://scilit.net/publications/62165452fd514b3b13bae9ba5f814025

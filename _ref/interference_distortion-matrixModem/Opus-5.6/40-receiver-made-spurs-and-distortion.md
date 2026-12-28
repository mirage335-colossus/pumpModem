# Spurs and distortion made inside the receive chain

27 December 2026 · research note · Opus 5.6 · summary of the
[review](reviews/review-receiver-spurs-and-distortion.md), which holds the
sources and conditions

## The short answer

- **Birdies are normal.** One laboratory found 8 to 41 internal tones in each of
  five modern Icom receivers with the antenna replaced by a dummy load. Some were
  warbles or noise bands, not clean lines.
- **A filter should not depend on knowing where a line comes from.** From
  recorded audio, a birdie and a real carrier can be indistinguishable.
- **Distortion is different from interference.** A line can be removed later. An
  overload, a limited signal or codec error has already changed the wanted
  signal, and no later filter restores it.

## Birdies

No published birdie list for the IC-7100 was found. The two laboratory reports on
it contain no such test, so their silence proves nothing. None of the clocks
checked has a whole-number harmonic in 145.8 to 146.0 or 435 to 438 MHz, but
regulators, the USB clock and mixing products were not covered. **A dummy-load
sweep of the station's own radio would answer this directly.**

How a line moves when the dial moves says something, but not everything:

| Line | When the dial rises 1 kHz | With the antenna removed |
|---|---|---|
| Real carrier | Falls 1 kHz in audio | Goes |
| Clock harmonic | **The same** | Stays |
| Tone made in the audio stage | Does not move | Stays |
| Synthesizer spur | May move by other amounts, or jump | Depends |

**On a public web receiver, retuning proves less still.** Moving its dial moves
only a software mixer. The New Mexico receiver's hardware stayed at 145.750 MHz
throughout, so a spur in its tuner, clock or supply would have held a fixed radio
frequency just as a real carrier does. The JO-97 and TO-108 lines remain
unidentified.

A line therefore belongs to one of three frames: fixed in audio, fixed at radio
frequency, or fixed relative to the satellite. After Doppler correction the first
two slide, at different rates.

## Gain control

- **One steady line does little harm up to about 20 dB over all the passband
  noise.** It lowers signal and noise together, so the hiss drops while the
  information survives. In a simulation of one web receiver's published gain rule
  the loss was 0.4 dB at +20 dB, 1.6 at +30 and 5.6 at +40.
- **A pulsed line does more.** If the gain swings by 20 dB and looks are added
  without rescaling, the loss is about 1.9 dB.
- **Slow gain control does not cause the "6 dB suppression" often quoted.** That
  belongs to a hard limiter. There a weak tone loses 6 dB relative to the strong
  one, but 3 dB relative to the noise, and only about 1 dB with noise alone.
- Turning gain control off is not a full escape. ARRL's laboratory saw strong
  nearby signals quiet the IC-7100 even then.

## Damage that no later filter can repair

| Cause | When it matters |
|---|---|
| Oscillator noise mixing with a strong neighbour | At 144 MHz, a −53 dBm carrier 20 kHz away would equal the IC-7100's own noise `[derived]`. A weak line cannot matter this way |
| Overload of a cheap tuner | False signals appeared suddenly from −62 to −68 dBm at full gain in one dongle test |
| Intermodulation | Needs two strong signals. Its products keep their place after the parents are filtered out |
| Limiting in a satellite relay | Up to 6 dB relative to a strong user, plus a mirror tone at 2f₁−f₂ that nobody sent. No measured curve was found for RS-44, JO-97 or TO-108 |
| 4-bit web audio | Harmless at the JO-97 level. See below |
| Wideband clipping in the sound path | Setting the audio level **too high** is the likelier mistake |

Simulated loss of a weak tone from the 4-bit codec used by many web receivers,
with a steady line of given power over **all** the noise in 2,400 Hz:

| Line | Loss |
|---|---:|
| 0 dB (about the JO-97 case) | 0.03 dB |
| +20 dB | 0.2 to 1.7 dB |
| +30 dB | about 5 dB |
| +40 dB | 7 to 16 dB |

This is spread over the whole passband. **Above about 25 to 30 dB, a filter after
the codec can only be partial**, and an uncompressed stream or another receiver
is the real remedy.

## The radio's own controls

| Control | Evidence | Reading for this modem |
|---|---|---|
| Noise reduction | Raised the displayed ratio and left the decoding threshold unchanged in two amateur tests | Off |
| Automatic notch | Acts in about 100 ms | Off: it could remove most of a held tone |
| Manual notch | 67 to 121 Hz wide, and **before** the gain control | The only radio control that protects the gain from one known line. Costs about 0.15 to 0.6 dB |
| Noise blanker | Works on very short pulses at wide bandwidth; distorts beside strong signals | Useful for pulses only |
| Filter width | Published advice is at least 2.5 kHz for weak-signal software | Keep it wide |

The satellite profile already turns off the blanker, noise reduction and both
notches. That agrees with this evidence.

The radio's filter shape also colours the noise. The IC-7100's "soft" shape was
5 to 7 dB down at 300 and 2,700 Hz, so a single noise figure for the whole
passband misjudges the edges.

## What was not found

- Any measured birdie list for the IC-7100 or for the web receivers used.
- Any line width or drift for a birdie, in hertz.
- A controlled test of weak-signal decoding with gain control on and off beside a
  strong carrier.

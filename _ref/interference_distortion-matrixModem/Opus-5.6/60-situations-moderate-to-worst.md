# Situations, from moderate to worst

27 December 2026 · research note · Opus 5.6 · a synthesis of the notes and
reviews in this directory. The grouping and the "what can help" column are this
pass's judgement, not measurements

## Structure decides the treatment, not the source

A filter never sees "a solar optimiser" or "lightning". It sees one of the
following structures. Strengths are examples from the reviews, not limits.

| # | Structure in the passband | Typical sources | What separates it from a wanted tone | What can help |
|---|---|---|---|---|
| 1 | Clean steady line | Clocks, receiver birdies, carriers | Lasts far longer than a tone | Past reference in the receiver's frame; per-cell limit |
| 2 | Steady line with width | Jittery oscillators, scatter, the New Mexico line | The same, but its skirts spread | A wider gap or a smooth weight. **Subtraction fails** |
| 3 | Several or many lines, combs | Mains, solar optimisers, computers | Even spacing, if it exists | As 1, until lines fill about half of the reference |
| 4 | Sliding line | A fixed line after Doppler correction; supplies warming up; other satellites | Moves smoothly | Undo a **known** motion first. Otherwise follow it, or limit each cell |
| 5 | Keyed line, or another station's tones | CW, FT8, Olivia, telemetry | Not the keyed schedule | Per-cell limit; the schedule itself |
| 6 | Sparse pulses | Distant lightning, switches | Much shorter than a tone, all frequencies at once | Limit or replace samples in time; per-look scaling |
| 7 | Dense pulses, mains bursts | Arcing lines, swept lamps, near storms | Short, but few clean gaps in 3 kHz | Blanking before the radio's narrow filter; partial help after it |
| 8 | Chirps lasting about one tone per bin | Chorus, some telemetry, sweeps | Moves to the *next* bin; the schedule does not | Per-cell limit; the schedule |
| 9 | Coloured or sloping floor | Radio filters, wide emissions | Smooth over frequency | Weight by the measured floor |
| 10 | Floor that rises and falls | Sun, static, gain control | None in frequency | Correct scaling in time. **The loss itself remains** |
| 11 | Even noise | VDSL, town noise, galaxy | None | **Nothing** |
| 12 | Distortion of the wanted signal | Overload, clipping, gain control, frequency jumps | It is the wanted signal, altered | Mostly prevention at the radio. See [note 40](40-receiver-made-spurs-and-distortion.md) |

## A ladder of severity

| Level | Example | Present receiver | What is known about improvement |
|---|---|---|---|
| **Quiet** | West Virginia and most VHF or UHF web recordings | Works | Any filter can only cost. Measured cost was 0 to 2.2 dB, depending on the filter |
| **Moderate**: a few lines up to about 30 dB-Hz | Fort Worth birdies | Loses 3 to 7 dB | Filters recovered nearly all of it |
| **Strong**: one line near 37 dB-Hz | New Mexico, JO-97 and TO-108 | Loses 14 to 18 dB; more with one window | Filters left 0 to 5 dB. The existing estimate, where it could run, left 1.5 dB. Either one recovers the live JO-97 message once it is centred offline |
| **Severe**: lines of 40 to 60 dB-Hz, or many at once | HF near other stations | Fails | Synthetic lines only: one filter held a **clean** line to 1.5 dB at 60 dB-Hz. A 25 Hz wide line of that strength is far harder |
| **Very severe**: lines with dense pulses | A noisy house on HF; a storm | Not tested | Calculated only. Pulses must be limited before the line stage |
| **Worst**: even noise, overload, or a line on a long hold | VDSL next door; a transmitter nearby; a steady line on a sub-9 kHz tone | Fails | **No filter found.** Move, retune, change antenna, wait, use more redundancy or change the held position |

## Combinations are harder than their parts

- **Line and pulses.** The line hides pulses from a blanker, and each blanked
  gap spreads the line. In the [chain comparison](calc/README.md), a line stage
  alone left about 20 dB of loss beside pulses 30 dB above the noise. A sample
  limiter, the line stage, tapered looks and a bounded score together left 1 to
  3 dB.
- **Line and Doppler.** A line is steady only in the receiver's own frame. A
  carrier from the satellite is steady only in the corrected frame. Each is a
  chirp in the other. An all-purpose stage may need to look in both.
- **Line and gain control.** A strong line sets the radio's gain. If it is keyed
  or fades, the wanted signal's level moves with it, and no later stage can
  know by how much without a reference.
- **Many lines and a short reference.** Median methods fail once about half the
  reference is occupied. Some HF bands come close.
- **Interference and quiet detection.** Anything that hides DATA also looks like
  the end of the message.

## Conditions that decide whether a filter is safe

| Profile | Longest time a position is held | Is "too long to be a tone" usable? |
|---|---|---|
| Short tones, 16 to 320 ms, 32 or more positions | Under a second | Yes, with a reference of a few seconds |
| 1.28 s tones | 1.28 s, or more if positions repeat | Yes, with 10 s or more |
| Tones of many seconds | Many seconds | Only with minutes of memory, and a line steady that long |
| Long holds, minutes to hours | The whole reference | **No.** The filter needs a different rule or must stay off |
| Few positions (2 or 4) | Several tones in a row by chance | Poor; and each erased position costs 0.6 to 1.5 dB |

**One filter setting cannot serve all of these.** The profile's hold time is
public configuration, so using it is not a security concern and does not need
the operator.

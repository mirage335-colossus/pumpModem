# Man-made emissions and other users

27 December 2026 · research note · Opus 5.6 · summary of the
[emissions review](reviews/review-man-made-emissions.md) and of
[section 7 of the repository review](reviews/review-repository-and-other-signals.md),
which hold the sources and conditions

## The short answer

**"Steady carrier" describes the crystal-timed sources and few others.** The
same power supply can appear as a line, a sliding line, a comb, a train of
pulses or plain noise, depending on frequency and bandwidth. An all-purpose
filter must handle that whole range, and some of it cannot be filtered at all.

## How common sources appear in a voice channel

| Source | Appears as | Movement | Notes |
|---|---|---|---|
| Crystal clocks, memory refresh | A steady line | Parts per million | The easiest case |
| Solar optimisers | **Dozens of lines** within about 500 Hz, near every multiple of 200 kHz | Very steady | One operator's detailed report; the 200 kHz pattern was confirmed by a study at 10 m |
| Small supplies and LED lamps, free-running | A wide, drifting line | One lamp moved 47 to 45 kHz over an hour of warm-up | At that average rate a harmonic near 7 MHz would drift about 90 Hz/s, or 112 Hz within a 1.28 s tone `[derived]` |
| LED lamps that sweep each half cycle | **Pulses**, 100 or 120 per second or a few times that | Sweeps tens of kHz in milliseconds | Three of four lamps in one laboratory. A notch finds nothing to remove |
| Supplies locked to the mains | A comb at 100 or 120 Hz | Follows the grid | Ten such lines within 1 kHz in one case |
| Supplies with deliberate jitter | Weaker lines, or a raised floor | A fixed fast sweep | Spreading passes emission tests; it does not remove energy |
| Mains harmonics | A comb at 50 or 60 Hz | About 1 Hz near 3 kHz | 33 to 40 lines in 2 kHz of audio, all from one unknown frequency |
| Arcing power lines | Bunches of nanosecond pulses, twice per cycle | None | Grows 20 dB when bandwidth grows tenfold, so remove it in the **widest** band available |
| Vehicle chargers, motor drives | Lines or bands | May be tuned while running | No measured width or drift was found |
| VDSL | Noise with a step of 15 to 20 dB | None | No line and no pulse. **Not filterable in a voice channel** |
| Computers | All of these at once | Changes with load, including the receiver program's own | Near-field measurements only |

More than fifty indoor recordings in Spain, taken on the mains wiring and not over
the air, contained pulse trains at 12.6 to 217 kHz,
usually only during fixed parts of the mains cycle.

### Two traps

- **Throwing away whole looks does not cure power-line noise.** Bursts recur
  every 8 to 10 ms, so nearly every 16 ms look is hit about equally. The quiet
  gaps lie inside the look.
- **An average noise figure does not say whether a channel has lines.** Surveys
  choose clear channels, use the quietest bins or discard single carriers. No
  survey was found that counts lines per kilohertz near 145 or 435 MHz.

## Other people's signals

The operator noted that the live interference was "definitely not at the
expected FSK rate/spacing". That was true there. **It cannot be the rule**,
because common modes share the modem's grids:

| Signal | What coincides with Matrix FSK |
|---|---|
| Olivia 32/1000 | 32 tones, 31.25 Hz apart |
| MFSK16 | 15.625 baud |
| FT8 | 6.25 baud; its tones last 160 ms and a transmission 12.64 s |
| PSK31, idle | Two lines 31.25 Hz apart |

What those signals lack is the **keyed, fresh position for each tone**. The
decoder already uses this at the end of its search. An early filter does not
know the schedule, so the most it can say is "this has been here longer than
any wanted tone", "this is shorter than any wanted tone" or "this is implausibly
strong". Each fails somewhere:

- *Too long* fails for long holds.
- *Too short* fails for the shortest profiles once a radio filter has stretched
  a pulse.
- *Too strong* fails for a strong wanted station.

A strong FT8 station in the passband can match the JO-97 line in power. It
moves every 160 ms among eight close tones, so a tracker with seconds of memory
would see a blur, react late and release late. A bounded
per-cell score would still limit its effect.

## What a wanted signal can do that looks like interference

These are measured on the modem's own signals. A filter that forbids them would
delete the message:

- SO-131's tones swept −328 to +164 Hz inside a 128 ms hold.
- "Lines" of 20 to 22 dB-Hz in the RS-44 recording are probably its own 1.28 s
  wanted tones, in [this pass's line census](50-field-evidence.md).
- A long-hold tone below 9 kHz is, by design, a steady line.

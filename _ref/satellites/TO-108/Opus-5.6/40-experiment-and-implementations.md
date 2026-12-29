# Experiment and possible implementations

**These are candidates, not proven designs.** None has been run through TO-108.
Better ones may well be found, especially once a good recording exists.

## Why not sweep 430–450 MHz

- **Time.** At 15 kHz steps and 0.65 s each, one rotation takes 867 s. The pass
  lasts 769 s. Each frequency would get less than one look, probably while the
  relay is closed.
- **Likelihood.** The relay accepts about 20 kHz. Oscillator error at 435 MHz is
  normally a few kHz, and AO-73's known extreme is 15 kHz.
- **Rules.** Only 435–438 MHz of that range is listed for Earth stations in
  [§97.209(b)](https://www.ecfr.gov/current/title-47/section-97.209). Whether a
  test emission aimed at a satellite is allowed elsewhere is a question for the
  licensee. This study found nothing that says it is. Amateur use of the band
  must also not interfere with government radiolocation
  ([§97.303](https://www.ecfr.gov/current/title-47/section-97.303)).
- **Other users.** 440–450 MHz holds repeaters, 432 MHz holds weak-signal work,
  and other satellites listen in 435–438 MHz.

If the near search fails while the **beacon is confirmed on**, widen it across
several passes. All of 435–438 MHz takes 200 slots, or about 130 s per rotation.

## Recommended first experiment

**Tones only, on a grid that repeats inside one opening.**

- **Grid, at the satellite:** 435.205 to 435.355 MHz in 15 kHz steps. That is 11
  slots. Any 20 kHz input band inside 435.195–435.365 MHz contains at least one.
- **Slot:** 0.5 s tone, then 0.15 s or less to retune. The frame takes about 7.2 s.
- **Guarantee:** any opening of 8 s or more contains a whole tone from every
  slot ([calculation](calc/survey_frame.out.txt)).
- **Order:** visit the slots out of sequence. A steadily rising sequence can be
  mistaken for drift or interference.
- **Controls:** send nothing for one frame in every eight. Vary where that frame
  falls.
- **Doppler:** compute each tone for the center of its own slot.
- **Identification:** send the call sign by an ordinary mode at the required
  intervals. §97.3 defines a test emission as one containing no information.

| If the openings are | Tone + gap | Slots that fit | Search span |
|---:|---:|---:|---:|
| 2 s | 0.25 + 0.15 s | 4 | 65 kHz |
| 5 s | 0.5 + 0.15 s | 6 | 95 kHz |
| **8 s** | **0.5 + 0.15 s** | **11** | **170 kHz** |
| 8 s, slower retune | 0.5 + 0.30 s | 9 | 140 kHz |
| 15 s | 0.5 + 0.15 s | 22 | 335 kHz |

**Measure the IC-7100's retune time first.** The 0.15 s is assumed. Check that
the radio accepts frequency commands while keyed, that no tone is sent while it
is moving, and that the last tone ends before each change. If it cannot do this,
use fewer slots with longer gaps.

**Manual fallback.** Alternate about 3 s at 435.275 and 3 s at 435.285 MHz all
pass, with a 10 s silence every minute. This tests the nominal band well and the
±15 kHz case partly.

**Drive.** Use a clean single tone with no visible ALC action. Start at a modest
level. The estimate gives a 5 W tone 17–35 dB-Hz above 10° in low noise.
A steady carrier is demanding on the final stage, so watch temperature and duty.

## What to record

1. **Raw I/Q, 145.880–145.940 MHz.** An inexpensive SDR at Cedar Park with a 2 m
   band-pass filter would hear its own return with no network delay. Test for
   desensitization with the 70 cm transmitter keyed.
2. **Remote audio.** A web receiver normally passes only a few kHz. Use several
   clients: one on the beacon, others spread across 145.915–145.935 MHz.
3. **Transmit log.** UTC, actual frequency, slot, key-down and key-up times.
4. **Everything off-pass too.** A few minutes before rise and after set show
   which lines are local.

Fort Worth sees nearly the same pass. Alamogordo reaches 26°, Denver 38° and
the New York area 9° ([table](calc/pass-2026-12-29-sites.out.txt)).

## Deciding what a trace is

| Test | Relayed tone | Ground or receiver source |
|---|---|---|
| Follows logged on and off times, after a constant delay | Yes | No |
| Moves down when the uplink steps up | Yes | No |
| Disappears in the silent frames | Yes | No |
| Steady after Doppler correction | Usually; may sweep after a restart | Normally bends |
| Same timing at two distant receivers | Yes | Unlikely |

**Steadiness alone is not proof.** Other satellites, and a correction mistake,
can also give steady lines. The on and off pattern is the strongest evidence.

**Which slot got through?** If the input filter has moved, the output still falls
in the same 20 kHz. The received frequency therefore cannot say which uplink
slot was heard. Timing can, if the delay is known to about 0.3 s. A more robust
option is a small second step within each tone, with a different size per slot.

## Reading the result

| Beacon bursts seen? | Tones seen? | Reasonable conclusion | Next step |
|---|---|---|---|
| Yes | Yes | The relay works. Measure opening length, offset and sweep | Short repeated MFSK words |
| Yes | No | Relay off, too weak, or moved beyond ±85 kHz | Repeat with more power margin, then widen within 435–438 MHz |
| No | Yes | The relay runs without its beacon | Repeat to confirm |
| No | No | Little learned from one pass | Record the beacon over many passes first |

## Possible implementations

**1. Passive beacon survey.** Schedule SatNOGS observations at 145.910 and
145.925 MHz, or record locally, for one to two weeks. Extract cycle length,
opening length and offset. No transmission is needed. *This is probably the
best value, because it says when transmitting is worthwhile.* It can start with
the same method used here.

**2. Tone-grid probe.** The experiment above, using existing Doppler and radio
control code. The receiver correlates the recording with the transmit log over a
range of delays, offsets and sweep rates. Use shuffled logs as a false-alarm
control. *Risks:* retune time, transmit clicks, web receiver delay.

**3. Beacon-triggered sending.** Watch the beacon and transmit when it appears.
In 2024 the wide block came several seconds after the beacon returned, so there
may be enough warning. *Risks:* detection delay, and an unproven link between
beacon and relay in 2026.

**4. Short repeated MFSK.** Words of 2–4 s sent back to back all pass, with
matching copies added across openings. Use shorter tones than 64 ms and wider
spacing than 62.5 Hz if sweeps are seen. *Risks:* sidelobes between copies,
larger search, and loss of sensitivity from shorter tones.

**5. Sweep-tolerant receiver.** Search sweep rate together with frequency, for
example ±2 kHz/s, and allow a new offset after every restart. This suits tones
and MFSK alike. *Risks:* more false alarms and computing time. The 1 kHz/s figure
comes from another carrier on the satellite, not from the relay.

**6. Long interleaved MFSK.** As already tried. It suits a relay with many
openings per message, or one that is continuously on but weak. The current
evidence favors neither.

A mixed frame is possible: about 4 s of MFSK at 435.275 MHz plus five offset
tones. It takes about 7.3 s, so it still fits an 8 s opening for the tones, but
the MFSK then needs words under 2 s. **Prefer separate passes**, tones first.

## Order of work

1. Record this pass, and send the tone grid if the control path is ready.
2. Check the beacon band before anything else in the recording.
3. Ask the operators of the two Bulgarian stations about their 27 December pass.
4. Run a passive survey for a week.
5. Choose the MFSK format from the measured opening length and sweep.

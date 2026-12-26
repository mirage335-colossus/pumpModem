# Received tone strength against time, RS-44, 26 December 2026

**Measured from archived recordings. One pass, one waveform, two receivers.
It is an example of what one real path did, not a distribution.**

On this pass the losses were slow. Strength moved by 11 dB over minutes at
the better receiver and showed no deep fade lasting one or two tones. One
receiver heard nothing for at least the first quarter of the message it
recorded, and one dip of about a minute appeared at both receivers at once.
Each word was sent in its own 123 s block, so these slow changes fell on
whole words: the words of one message differed by 5 dB or more in received
energy at each site, and New York lost the first word outright.

The figures come from [fade_record.out.txt](fade_record.out.txt). Evidence
labels follow the [research brief](../../reviews/research-brief.md).

## 1. What was measured

The transmission was the four-word message `ab3pi` sent from Cedar Park,
Texas through RS-44 on 26 December 2026. Each word occupied 122.88 s: 96
tones of 1.28 s on a 31.25 Hz lattice, three copies of each of 32 labels,
with no interleaving between words. The
[archived record](../../../../satellite/Astra-6.3/measurements/rs44-matrix-20261226/README.md)
holds the recordings and the decoder replays. That record gives the
opening as 13:35:07.264 UTC.

Three public receivers recorded demodulated audio:

| Receiver | Listening recording | Starts | Predicted elevation during the data |
|---|---|---|---|
| KD5OH, Alamogordo, New Mexico | `KD5OH-20261226-133556Z.wav` | opening + 48.736 s | 8.6° rising to 17.5°, then 13° |
| W2NDG, Highland, New York | `W2NDG-20261226-133556Z.wav` | opening + 48.736 s | 6.5° rising to 55° |
| Wellsburg, West Virginia | `WV-20261226-133410Z.wav` | opening − 57.264 s | 10° rising to 81°, then 70° |

Elevations are the archive's orbit predictions [modelled]. The uplink
station saw the satellite between 19° and 32°. New Mexico and New York are
about 2,975 km apart [derived from the two town positions].

Both useful recordings begin 48.736 s after the opening. The first 39 of
the 96 tones of word 1 were never recorded at either site. That is a late
start by the listener, not a property of the path.

## 2. Findings

Strength is given in dB over the median noise bin, explained in section 4.
A tone is "found" at 14 dB or more.

### 2.1 New Mexico: slow change, no deep short fades [measured]

- Words 2 and 3: the tone was found in 185 of 192 slots. The seven misses
  all fall in the last 15 slots of word 3, where the level was already
  falling.
- Block medians over 20.48 s ranged from 14.5 to 25.8 dB through the
  record, an 11 dB range. The level rose from 16.5 dB at the start of the
  recording to 25.8 dB at 246 s after the opening, fell to 20 dB by 300 s,
  dipped to between 14.5 and 16.0 dB from 348 to 409 s, and ended near
  18 dB.
- About its local median over 25 slots, the strength had a standard
  deviation of 2.0 dB. Adjacent slots were uncorrelated (+0.01 at 1.28 s).
  No found slot lay 6 dB or more below its local median. Consecutive slots
  differed by 2.1 dB at the median and 4.3 dB at the 90th percentile.
- Part of that 2.0 dB is not fading. Strength rose with tone frequency by
  about 4 dB across the audio band (medians 19.3 to 20.2 dB from 900 to
  1,800 Hz, 22.7 to 23.6 dB from 2,100 to 3,000 Hz). Tone positions are
  keyed, so a fixed tilt looks like slot-to-slot scatter. A uniform 4 dB
  tilt alone gives about 1.2 dB [derived], and the estimate's own noise
  adds about 0.7 dB at this strength [derived].
- In word 4 the median was 17.1 dB, 4 dB below words 2 and 3, and the tone
  was missing in 11 of 96 slots, in runs of up to 4 slots (5.1 s).

A fade shorter than one 1.28 s slot is averaged by this method and cannot
be seen. The record therefore says nothing about fading faster than about
one second.

### 2.2 New York: nothing at first, then a weak signal [measured]

- Recorded part of word 1 (57 slots, 73 s): the tone was found in 1 slot,
  at the detection floor. The satellite was then between 9° and 15°
  elevation at New York [modelled]. The cause is not known. The archive's
  native replay did not admit word 1 at New York either.
- Words 2, 3 and 4, counting only slots whose tone lay inside the New York
  audio passband and was found at New Mexico: found in 54 of 83 (65 %), 59
  of 81 (73 %) and 25 of 74 (34 %).
- Misses came in runs: up to 9 slots (11.5 s) in word 2, 6 slots (7.7 s)
  twice in word 3, and 12 slots (15.4 s) twice in word 4. Those runs
  count only the slots of the line above, with the others skipped.
  Counting every slot, including tones outside the New York passband,
  the longest runs without a tone were 31 slots (39.7 s) in the recorded
  part of word 1, 10 slots (12.8 s) in word 2, 6 slots (7.7 s) in word 3
  and 24 slots (30.7 s) in word 4. The all-slot runs are upper figures
  for the path, because some of their slots were lost to the receiver's
  filter (section 2.4).
- Where found, the New York tone had a median of 17.7 dB, 3.7 dB above the
  14 dB floor. Many of its misses are therefore a tone a few dB under the
  floor, not a total loss. **The New York record shows a weak signal moving
  by several dB over tens of seconds. It does not show on/off blockage,
  except during word 1.**
- New York's strongest stretch (246 to 287 s, 11 of 11 and 14 of 14 found,
  medians 22.3 and 23.1 dB) came at 27° to 33° elevation. It was weakest in
  word 4, at 44° to 55°. West Virginia, at up to 81°, recovered nothing.
  Higher elevation did not mean a stronger signal at these receivers. Their
  antennas are not documented here.

### 2.3 One dip was common to both receivers [measured]

From 348 to 409 s after the opening New Mexico found the tone in 32 of 48
slots (9, 8 and 15 of 16 per block) with block medians of 16.0, 15.6 and
14.5 dB. In the same three blocks New York found 7 of 16, 0 of 13 and 3 of
15. Before it, from 266 to 307 s, New Mexico found 32 of 32 and New York
29 of 29.

Over the 137 slots where both receivers showed the same tone, the two
strengths in dB had a correlation of 0.46.

A loss that appears at two receivers 2,975 km apart at the same time is
consistent with a cause on the uplink or at the satellite [review
inference]. This is one event, so coincidence is not excluded. If the
cause was common, a second receiving site would not have removed it. The
measurement cannot separate uplink obstruction, satellite attitude and
transponder loading by other users.

### 2.4 A loss fixed in frequency, not in time [measured]

The tones occupied 965 to 2,993 Hz in the New Mexico audio. The New York
audio passband was 3 dB down at 2,710 Hz and 13 dB down at 2,812 Hz
([spectrum-W2NDG.txt](spectrum-W2NDG.txt)), because the signal sat about
1.6 kHz from where that receiver had been tuned. In words 2 to 4, 32 of
288 slots (11 %) carried a tone above that edge. New York found 5 of them,
all between 2,700 and 2,850 Hz, and none of 18 above 2,850 Hz.

Positions are keyed, so this removed a scattered ninth of every word's
tones, the same share of each word. No arrangement in time changes that
kind of loss.

### 2.5 Other signals shared the band at New Mexico [measured]

The control test in section 5 passed in 9 of 57, 17 of 96, 6 of 96 and 19
of 96 slots of the four words at New Mexico, and in 3 of 11 slots after
the data. It passed in 0 of 356 slots at New York and 0 of 439 at West
Virginia. Other narrow signals of 14 to 19 dB were therefore present in
the New Mexico passband in 6 % to 20 % of slots.

Two consequences follow. A New Mexico tone in the weakest class (14 to
17 dB) has roughly that chance of being another signal, so the New Mexico
counts in word 4 and at the end of word 3 are upper figures. And an
interval in which the wanted tone is lost does not always contain only
ordinary noise. The archive records that New Mexico needed interference
attenuation to recover words 1 and 4.

### 2.6 Energy received per word [measured, with a derived scale]

Summing tone energy over noise density across each word's recorded slots
gives the table below. The lower figure counts found tones only. The upper
figure adds every other recorded slot at the 14 dB floor. The last column
is the score of the archive's native replay, a relative figure without
units.

| Site | Word | Slots recorded | Summed Es/N0, dB | Below the strongest word, dB | Native replay score (cutoff) |
|---|---|---|---|---|---|
| New Mexico | 1 | 57 | 34.4 | 6.2 to 6.3 | 14.14 (8.73) |
| New Mexico | 2 | 96 | 40.6 | 0 | 18.33 (6.70) |
| New Mexico | 3 | 96 | 40.2 | 0.4 | 18.36 (6.70) |
| New Mexico | 4 | 96 | 35.0 to 35.3 | 5.4 to 5.6 | 15.30 (6.70) |
| New York | 1 | 57 | 12.8 to 29.7 | 10.9 to 27.8 | not admitted |
| New York | 2 | 96 | 34.4 to 35.3 | 5.3 to 6.3 | 11.70 (8.73) |
| New York | 3 | 96 | 37.2 to 37.6 | 3.1 to 3.5 | 15.22 (6.70) |
| New York | 4 | 96 | 29.7 to 33.2 | 7.4 to 10.9 | 7.29 (6.70) |

Within each site the replay score rises with the measured energy. New
York word 4, the weakest admitted word, passed its cutoff narrowly.

**The words of one message did not receive equal energy.** At New Mexico
the fully recorded words differed by 5.4 to 5.6 dB. At New York the three
admitted words differed by 3.9 to 7.9 dB, and word 1 received nothing
measurable.

If each site's received energy had been shared evenly among the four
words, each word would have had 38.4 to 38.5 dB at New Mexico and 33.5 to
34.8 dB at New York [derived: arithmetic on the table, with the unrecorded
39 slots counted as nothing]. The New York figure is at or above the 29.7
to 33.2 dB of the weakest word that New York did decode, and close to its
word 2. As flown, New York decoded three words and rendered `bdpi`.

This supports, for one real pass, the statement in the
[calculations](../../calc/README.md) that even sharing of a message's
received energy among its words would have turned a lost word into four
words near the level of a decoded one [review inference]. It does not show
that such a receiver would have decoded all four. That depends on finding
timing and frequency without the beginning, on the conditions of the
energy rule, and on the real scorer. For scale only, the idealised
equal-weight energy detector of the calculations needs 20.46 dB with one
energy per tone and 26.99 dB with 3,200 energies per word. The flown
profile takes 40 looks per tone, 3,840 energies per word. The real scorer
normalises and limits its energies, so these are not its thresholds.

## 3. What this does and does not support

It supports these statements about this pass:

1. The interruptions that mattered lasted tens of seconds to minutes: a
   site that heard nothing for the first 73 s it recorded, a dip of about
   60 s seen at both sites, and a level change of several dB between
   words.
2. Losses of that length fell on single words because each word occupied
   one contiguous 123 s block.
3. A second, independent kind of loss, fixed in frequency, removed 11 % of
   one receiver's tones.
4. The better receiver showed no evidence of deep fading at the 1.28 s
   scale.

It does not support:

- any statement about how often such losses occur, at this or any other
  site, satellite or elevation;
- any statement about fading faster than about one second;
- an absolute signal level, a path loss or a link margin;
- the cause of any loss named above.

## 4. Method

1. [tone_envelope.cpp](tone_envelope.cpp) cuts each recording into 1.28 s
   slots on the transmission's time grid, transforms each slot with a
   rectangular window zero-padded to 32,768 points (0.244 Hz bins), and
   lists the five strongest lines between 950 and 3,050 Hz that are at
   least 20 Hz apart. Strength is line power over the median bin power
   between 1,000 and 2,600 Hz, a band inside the flat passband of all
   three recordings.
2. For a steady tone filling the slot, tone energy over noise density is
   that ratio times ln 2, less one: the printed dB less 1.59 dB for a
   strong line [derived; stated in the source].
3. [fade_record.py](fade_record.py) removes lines that stay at one
   frequency for three slots, then tracks the lattice phase (line
   frequency modulo 31.25 Hz) through the record by dynamic programming.
   The track may move 1 Hz per slot. The strongest line within 1.5 Hz of
   the track is taken as the tone.
4. No payload and no keyed tone schedule is used. The method only knows
   the slot length, the lattice spacing and the opening time.

Reproduce from this directory:

```bash
g++ -O2 -std=c++17 tone_envelope.cpp -o /tmp/tone_envelope
```

Then run the tool on each recording with the grid offset, slot, search
band and noise band shown in the first lines of each `*-lines.txt`
(offsets −48.736 s for New Mexico and New York, +57.264 s for West
Virginia), and finish with `python3 -I fade_record.py`.

## 5. Checks

- **Control track.** The same test half a lattice step (15.625 Hz) from
  the tracked phase, where the modem sends nothing. It measures how often
  another signal passes the test.
- **A receiver with no signal.** West Virginia, through the same steps:
  no tone and no control pass in 439 slots.
- **Two receivers.** Both hear the same tone, so the difference of their
  two line frequencies is the difference of their tuning errors. It moves
  slowly (−37.6 to +46.4 Hz over the record) and does not depend on the
  tone sent. A slot is confirmed when that difference lies within 3 Hz of
  its running median. The same tone was confirmed at both in 138 slots
  over the whole record, 137 of them in words 2 to 4 (the count used in
  section 2.3).
- **Agreement with the decoder.** The replay score ranks the words as the
  measured energy does at each site (section 2.6).

One earlier version of this analysis used a search band of 1,400 to
2,600 Hz and produced false dropouts, because a third of the tones lie
outside it. Identical dropouts at two sites 2,975 km apart exposed the
error. The same version took its noise reference from 950 to 3,050 Hz,
which biased the New York strengths about 0.9 dB high because part of that
band is outside the New York passband. The New York counts moved by up to
23 slots per word when this was corrected, which shows how close that
signal sat to the detection floor.

## 6. Limits

- **Blind.** Without the keyed schedule a slot reported as "no tone" has
  between nothing and about 14 dB of strength. Its true depth is unknown,
  and a tone below the floor is indistinguishable from an absent one.
- **Timing.** Slot timing rests on network-delayed audio, uncertain by a
  few hundred milliseconds. A tone split between two slots reads lower in
  both, by the same amount in every slot.
- **Coherence.** The estimate integrates a whole slot. A tone whose
  frequency moved more than about 0.4 Hz within the slot reads lower than
  its energy.
- **Scale.** Strength is relative to each recording's own noise. The
  audio passed through each receiver's gain control and the archive's
  normalisation, which change signal and noise together.
- **Receivers.** These are public receivers with undocumented antennas,
  surroundings and filters. Their behaviour at high elevation says
  nothing about a station built for satellite work.
- **Sample.** Four words, 7.5 minutes, one pass.

## 7. A better measurement that was not made

The archived raw streams and the public tone schedule would allow the
energy at each tone's own position to be read in every slot, including
slots where the tone is below the noise. That gives a signed estimate of
fade depth instead of a floor, and it would replace the bounds in section
2.6 with values. It needs the modem's schedule code and was left for a
later pass.

## 8. Files

| File | Content |
|---|---|
| [tone_envelope.cpp](tone_envelope.cpp) | Per-slot line lists and average spectra from a recording |
| [fade_record.py](fade_record.py) | Tracking, checks and all tables |
| [fade_record.out.txt](fade_record.out.txt) | The output quoted above |
| `KD5OH-lines.txt`, `W2NDG-lines.txt`, `WV-lines.txt` | Line lists, 950 to 3,050 Hz, noise reference 1,000 to 2,600 Hz |
| `spectrum-KD5OH.txt`, `spectrum-W2NDG.txt`, `spectrum-WV.txt` | Average audio spectrum of each recording in 31.25 Hz steps |

The recordings themselves stay in the
[archive](../../../../satellite/Astra-6.3/measurements/rs44-matrix-20261226/README.md)
and are not copied here.

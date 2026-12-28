# Interference and distortion made inside the receive chain or the relay

27 December 2026 · evidence review for the
[research brief](research-brief.md) · research only

Arithmetic and small simulations:
[script](scripts/review-receiver-spurs-and-distortion.py),
[output](scripts/review-receiver-spurs-and-distortion.out.txt).
Blocks of that output are cited as "calc A" to "calc H".

**Label key.** `[measured]` a laboratory or field measurement ·
`[documentation]` a manufacturer's document or published source code ·
`[operator report]` one person's account · `[proven]` a theorem ·
`[derived]` arithmetic from stated values · `[simulated]` this review's
simulation of a published rule · `[review inference]` this review's judgement
· `[from memory, unverified]`.

## 1. Findings

1. **Birdies are normal.** One laboratory listed 8 to 41 internally generated
   tones in each of five modern Icom receivers, with the antenna replaced by a
   50 ohm load. Most were near the bottom of the S-meter. The strongest reached
   S5 to S6, or −85 dBm in a wideband receiver. `[measured]` (section 2.2)
2. **No published birdie list for the IC-7100 was found.** The two laboratory
   reports on it do not include a birdie test, so their silence is not evidence
   that it has none. The manual mentions harmless DSP noise while
   two controls are turned, but lists no birdie frequencies. (section 2.4)
3. **On a public web receiver, moving the dial does not reveal a birdie.** The
   web dial moves a digital mixer. The hardware oscillator stays put, so a spur
   made in the hardware holds a fixed radio frequency exactly as a real carrier
   does. The JO-97 and TO-108 lines were recorded on a receiver whose hardware
   centre stayed at 145.750 MHz with 3.2 MS/s sampling. They could be either.
   `[review inference]` from recorded profile data (section 2.6)
4. **The JO-97 line was not overwhelmingly strong.** Its power was about equal
   to all the noise in the audio passband, between −1 and +3 dB relative to
   noise in 2,400 Hz. `[derived]` At that strength neither the receiver's
   software gain control nor its 4-bit audio codec costs a weak tone more than
   about 0.1 dB. `[simulated]` The harm must have come later, in the search and
   scoring. `[review inference]` (section 3.4)
5. **The 4-bit codec becomes harmful only for much stronger lines.** It adds a
   nearly flat error floor about 19 to 29 dB below the *total* signal. A line
   20 dB above all passband noise costs a weak tone 0.2 to 1.7 dB, 30 dB costs
   about 5 dB and 40 dB costs 7 to 16 dB. The loss is spread over the whole
   passband, so no later notch can recover it. `[simulated]` (section 3.3)
6. **Gain control on a steady line is mostly harmless to signal-to-noise
   ratio.** It lowers signal and noise together. It does damage when it follows
   the beat between two signals, when the line pulses, or when a later stage
   has fixed noise. Laboratory notes on the IC-7100 report that a strong nearby
   signal quieted it **even with AGC off**. `[measured]` (section 4)
7. **The "6 dB suppression" rule needs a condition.** In an ideal hard limiter
   a weak signal loses 6 dB relative to a strong constant-amplitude signal, but
   only 3 dB relative to noise that passed through the same limiter. With noise
   alone the loss is about 1 dB. `[proven]` A gain control slower than the beat
   between the signals produces none of this suppression. `[simulated]`
   (section 6)
8. **Some damage cannot be filtered out afterwards:** noise from the receiver's
   own oscillator mixing with a strong neighbour, converter overload,
   intermodulation products landing on wanted tones, limiting in the relay, and
   codec error. (section 5)
9. **Radio noise reduction should be off, wide bandwidth kept, and automatic
   notch avoided.** This is the published advice of the WSJT-X lead author for
   weak-signal decoding. The IC-7100's automatic notch acts within about
   100 ms, less than one tone of the slower Matrix profiles. (section 7)
10. **USB audio is a weak candidate.** Converter noise sits 38 dB or more below
    receiver noise at ordinary levels. The often-described 1 kHz "USB packet"
    tone was found only in forum accounts. (section 8)

## 2. Birdies

### 2.1 How they arise

A birdie is a tone the receiver makes itself. The routes are:

- **Clock harmonics.** A reference, processor, USB or display clock has
  harmonics at exact multiples. One falls inside the tuned band and enters by
  leakage.
- **Mixing products.** Harmonics of one oscillator meet harmonics of another,
  or of a clock, at an intermediate frequency.
- **Synthesizer spurs.** A direct digital synthesizer has tones beside its
  wanted output. Phase truncation limits them to about −6.02·P dBc for P phase
  bits; 12 bits gives −72 dBc.
  [Analog Devices tutorial, section 4](https://www.analog.com/media/en/training-seminars/design-handbooks/Technical-Tutorial-DDS/Section4.pdf)
  `[documentation]` The converter adds harmonics that fold back at multiples of
  the synthesizer clock.
- **Power conversion.** Switching regulators put a comb, often drifting, on
  internal supplies.
- **Overload artifacts**, which appear only with strong antenna signals
  (section 5).

Two properties of synthesizer spurs matter for a retuned receiver:

- Their position and size depend on the exact tuning word.
  [AN-1396](https://www.analog.com/media/en/technical-documentation/application-notes/AN-1396.pdf)
  `[documentation]`
- In a manufacturer's 12-bit example, a clock-to-output ratio of exactly 40
  gave a spurious-free range of 77 dBc. A slightly different ratio gave
  94 dBc.
  [MT-085](https://www.analog.com/media/en/training-seminars/tutorials/MT-085.pdf)
  `[documentation]` A small Doppler step can therefore make such a spur appear,
  vanish or jump. `[review inference]`

A synthesizer spur needs a real signal to act on. It is heard when a strong
signal sits at the spur's offset from the dial. A clock harmonic needs no
antenna signal at all. `[review inference]`

### 2.2 Published counts and levels

Adam Farson (VA7OJ/AB4OJ) tuned each radio with the antenna input terminated in
50 ohms and logged each tone. One unit of each model was tested. All
`[measured]`; all reports opened.

| Receiver (report issue) | Entries | Range covered by entries | Strongest | Kinds noted |
|---|---:|---|---|---|
| [IC-9700](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf) (Iss. 5, 2021) | 8 | 147.455–1,248.990 MHz | S5 at 1,248.990; S2 at 438.585 | tones |
| [IC-7300](https://www.qsl.net/ab4oj/icom/ic7300/7300notes.pdf) (Iss. 5, 2020) | 14 | 79 kHz–62 MHz | S6 at 79 kHz | steady tones, warbles, noise bands 10 and 30 kHz wide |
| [IC-7610](https://www.qsl.net/ab4oj/icom/ic7610/7610notes.pdf) (Iss. 8, 2020) | 12 | 38 kHz–58.9 MHz | S5 at 1,364 kHz | steady, fluctuating, warble |
| [IC-705](https://www.qsl.net/ab4oj/icom/ic705/705notes.pdf) (Iss. 9, 2022) | 20 | 1.095–193.5 MHz | S3 at 64.511 MHz | tones |
| [IC-R8600](https://www.qsl.net/ab4oj/icom/r8600/r8600notes.pdf) (Iss. 2, 2019) | 41 | 2.6–2,979 MHz | −85 dBm at 1,852.4 MHz | tones, one beat; −85 to −130 dBm |

The strongest IC-R8600 entry is about 45 dB above the weakest. An S-meter
reading of S0 is not zero: these radios' meters start well above the noise
floor. On the IC-7100, S0 corresponded to −92 dBm on HF with the preamplifier
off, about 30 dB above its noise floor.
[Farson, IC-7100](https://www.qsl.net/ab4oj/icom/ic7100/7100notes.pdf), tables
2 and 12 `[measured]` So "S0" birdies can still be strong lines for a detector
working below the noise. `[review inference]`

**The entries form recognisable combs.** Ten of the 20 IC-705 entries lie
within 3 kHz of multiples of 3.072 MHz, an audio-clock frequency. Chance would
give 0.04. The IC-9700's 147.455 MHz entry is 48 × 3.072 MHz to within 1 kHz.
`[derived]`, calc A2. The attribution to an audio clock is this review's
inference, not Farson's.

**Other receivers.**

- RTL-SDR dongles: harmonics of the 28.8 MHz reference were clearly visible to
  at least 1 GHz. The R820T type had few other birdies; the E4000 type had many.
  One unit of each.
  [HB9AJG, 2013](https://wiki.kewl.org/_media/downloads:hb9ajg.pdf), opened
  `[measured]` The fifth harmonic falls at 144.0 MHz.
- Airspy HF+ Discovery: seven visible spurs radiated from its antenna socket,
  all below −150 dBm/Hz. Received internal spurs of −116 to −128 dBm vanished
  under atmospheric noise once an HF antenna was connected.
  [Schiffhauer, 2019](https://www.rtl-sdr.com/wp-content/uploads/2019/08/Spurious.pdf),
  opened `[measured]` Band noise at 145 and 435 MHz is far lower than at HF, so
  that comfort does not carry over. `[review inference]`

ARRL's [2010 test manual](https://www.arrl.org/files/file/Technology/tis/info/pdf/Procedure%20Manual%202010%20with%20page%20breaks.pdf)
measures blocking, reciprocal mixing and intermodulation. A text search of it
found no use of the word "birdie". `[documentation]`

### 2.3 How they move

| Class | Audio movement when the dial rises 1,000 Hz (USB) | Survives a disconnected antenna? |
|---|---|---|
| Real carrier | −1,000 Hz | No |
| Clock harmonic entering at the tuned frequency | −1,000 Hz | Yes |
| Product made after the last tuned mixer, or an audio-stage tone | 0 | Yes |
| Outside signal leaking straight into a fixed intermediate frequency | 0 | **No** |
| Second harmonic of the tuned oscillator against a clock harmonic | ±2,000 Hz | Yes |
| IC-7100: harmonic k of the synthesizer before its × 4 (VHF) or × 8 (UHF) multiplier | ±250·k or ±125·k Hz | Yes |
| Synthesizer spur acting on a strong signal | other multiples, may jump | No |
| Image of a real carrier | +1,000 Hz | No |

`[derived]`, calc A3 for the linear cases, assuming the oscillator is above the
signal as in the IC-7100. Two consequences:

- **The first two rows move identically.** Tuning alone cannot separate a clock
  harmonic from a real carrier. HB9AJG makes the same exception: most of the
  birdies he saw gave themselves away by moving when retuned, but the clock
  harmonics did not. `[measured]`
- **"Fixed in audio" does not prove an internal origin.** The IC-7100 rejects a
  signal at its 124.487 MHz first intermediate frequency by only 47 dB
  (Farson) or 48 dB (ARRL) when tuned to 144 MHz. `[measured]` The manual lists
  this exception. A strong outside signal there would sit still in the audio.

After Doppler correction the pattern changes again. A line with fixed radio
frequency slides at the satellite's Doppler rate. A line fixed in raw audio
slides by the dial steps instead. `[derived]`

**Stability.** Farson separated "steady", "fluctuating" and "warble" tones and
noise bands up to 30 kHz wide. So a birdie need not be a clean line.
`[measured]` No source was found giving a birdie's line width or drift in hertz.
A clock harmonic inherits the clock's fractional stability: 1 ppm is 146 Hz at
145.9 MHz and 435 Hz at 435 MHz. `[derived]`

### 2.4 The IC-7100 in particular

The [service manual](https://ok2haz.ok2kld.cz/ok2haz/wp-content/uploads/2017/01/IC-7100_service_manual.pdf)
(read through an archive copy) gives the frequency plan: `[documentation]`

- 41.344 MHz temperature-compensated reference.
- Reference × 3 = 124.032 MHz second oscillator; × 9 = 372.096 MHz clock for
  the first synthesizer.
- First synthesizer output 38.62–77.24 MHz, multiplied by 4 for VHF and by 8
  for UHF.
- Reference ÷ 4 = 10.336 MHz clock for a second synthesizer making 419 kHz.
  (One paragraph prints 491 kHz; the diagrams and 455 − 36 = 419 agree on 419.)
- Intermediate frequencies 124.487 MHz, 455 kHz and 36 kHz.
- Processor crystals of 12.288 and 19.6608 MHz.

**None of these clocks has a whole-number harmonic inside 145.8–146.0 or
435–438 MHz.** `[derived]`, calc A1. The nearest in the 2 m band is
12 × 12.288 = 147.456 MHz, where the IC-9700 does show a birdie. This does not
clear the radio: processor-internal clocks, the USB hub clock, regulators and
higher mixing products are not in the calculation.

Multiplication raises synthesizer spurs with the carrier: by 12 dB for × 4 and
18 dB for × 8. `[derived]` The number of phase bits was not found, so the
absolute level is unknown.

The full manual says that faint noise heard while turning the RF gain or manual
notch controls comes from the DSP unit and is not a fault. `[documentation]` A search summary also
attributed to the manual a general warning about spurious signals near some
frequencies. This review did not find that sentence in the copy it searched and
does not rely on it.

### 2.5 Telling a birdie from an on-air signal

From the table above, in order of how much each test settles:
`[review inference]`

1. **Replace the antenna with a 50 ohm load.** Farson's method. A line that
   stays is internal. A line that goes may still be an internal product of a
   strong outside signal.
2. **Change the hardware tuning**, not only the software dial.
3. **Compare a second receiver of a different design** at the same moment.
4. **Insert a known attenuator.** A real signal falls by the attenuation. A
   third-order product falls three times as fast, in dB. An internal birdie
   does not fall.
5. **Look before and after the wanted transmission.** This shows only that the
   line is not the wanted signal.

A decoder working from recorded audio can do none of the first four. It can
only recognise that a line is persistent and does not follow the wanted
schedule. For choosing a filter that may be enough, because the origin does not
have to be known. `[review inference]`

### 2.6 What this says about the two recorded lines

The [capture log](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/captures/profiles.tsv)
shows the New Mexico receiver at a fixed 145.750 MHz centre, 3.2 MS/s, with
ADPCM audio, during both passes. The [field record](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md)
puts the lines at 145,870,365 Hz and 145,931,451 Hz: 120.365 and 181.451 kHz
above that centre. `[derived]`

- The line's constancy through dial changes rules out an **audio-stage**
  artifact.
- It does **not** rule out any artifact of the tuner, its clock, its converter
  or its supply. Those also stay fixed while the hardware centre is fixed.
- It does not rule out an I/Q image. The mirror frequencies would be
  145.629635 and 145.568549 MHz.
- The same field study used candidate lines at 145,931,444 Hz in New Mexico and
  145,931,901 Hz in Fort Worth during TO-108. They differ by 457 Hz, or
  3.1 ppm, which is within the frequency error of inexpensive receivers.
  If both were real lines, a shared outside source or a shared clock frequency
  in similar hardware would each explain them. The record calls these trial
  parameters, so this is weak evidence.

A receiver with another hardware centre, or a wideband recording, would settle
it. `[review inference]`

## 3. Public web receivers

### 3.1 Tuner and converter artifacts

- **Centre spike.** Both dongle types showed a peak at the centre of the
  spectrum, removable or reducible by DC correction. The direct-conversion
  E4000 also had a broad hump there. `[measured]` (HB9AJG) It is a fixed line at
  the hardware centre.
- **I/Q image.** The E4000 rejected its image by 21 dB at 435 MHz without
  correction and about 50 dB with it. The R820T uses a low intermediate
  frequency and did not show the problem. `[measured]` One unit each.
- **Aliases.** Signals outside the sampled band folded back in both types. Some
  move the wrong way when retuned and some keep their frequency but change
  level. `[measured]` (HB9AJG)
- **Overload.** With 145 MHz input at full gain, a single signal of −62 to
  −68 dBm caused many false signals. They appeared within a 1 dB
  increase. The R820T was exposed to signals within about ±3 MHz. Its automatic
  tuner gain made the limit about 10 dB worse. `[measured]` A strong local 2 m
  transmitter could therefore create short-lived false lines on such a
  receiver. `[review inference]`
- **KiwiSDR.** Its quick-start guide shows two strong medium-wave stations
  raising the noise floor and producing products every 9 or 10 kHz up to
  30 MHz. It warns that small switching supplies run at 20–170 kHz with
  unstable harmonics many kilohertz wide.
  [KiwiSDR quick start](http://kiwisdr.com/quickstart/) `[documentation]`
  Farson could not measure its reciprocal mixing because the converter driver
  appeared to overload first; noise power ratio was 49–55 dB against a
  theoretical 65–88 dB.
  [Farson, 2019](https://qsl.net/ab4oj/test/docs/kiwi_sdr_notes.pdf)
  `[measured]`
- **A false comb traced to overload.** One RX888 owner saw lines at exact 10 kHz
  multiples and suspected the receiver. A 6 dB attenuator greatly reduced them.
  [ka9q-radio group, 2024](https://groups.google.com/g/ka9q-radio/c/X9N1Q7ZtnpY)
  `[operator report]`

### 3.2 Gain control in software

**KiwiSDR.** The published [source](https://github.com/jks-prv/KiwiSDR) applies
gain control to the complex signal after the passband filter, then converts to
audio. It uses the peak in an 18 ms window, a 2 ms attack, and by default a
1,000 ms decay, a −100 dB threshold and a slope of 6. Gain control and audio
compression are both on by default. `[documentation]`

**OpenWebRX.** The published source for SSB takes the real part and then applies
gain control to individual real samples.
[Chain](https://github.com/jketterl/openwebrx/blob/master/csdr/chain/analog.py),
[gain control](https://github.com/jketterl/csdr/blob/master/src/lib/agc.cpp).
Its defaults cut the gain by 10% per sample above the reference, hold for 200
samples and recover by 0.1% per sample. At 12 kHz that is a hold of 17 ms and a
recovery of roughly 100 dB/s. ADPCM audio is the default. `[documentation]`,
rates `[derived]` The New Mexico site runs a fork, OpenWebRX+, whose code was
not checked.

This review simulated the OpenWebRX rule with noise and one steady line.
`[simulated]`, calc E3

| Line relative to noise in 2,400 Hz | Noise level out, relative to no line | Weak-tone S/N₀ change |
|---:|---:|---:|
| none | 0 dB | −0.1 dB |
| 0 dB | −2 dB | −0.1 dB |
| +10 dB | −8 dB | −0.1 dB |
| +20 dB | −15 dB | −0.4 dB |
| +30 dB | −21 dB | −1.6 dB |
| +40 dB | −23 dB | −5.6 dB |

So the audible hiss falls sharply while the information survives up to about
+20 dB. A detector with a fixed scale would see a large change; one normalised
to its own noise would see almost none.

### 3.3 The 4-bit audio codec

IMA ADPCM sends the difference from a prediction in 4 bits and adapts its step
from one of 89 sizes. The step shrinks slowly, by one table entry per small
code, and grows by up to eight entries per large code.
[IMA recommended practice](https://www.cs.columbia.edu/~hgs/audio/dvi/IMA_ADPCM.pdf),
[KiwiSDR implementation](https://github.com/jks-prv/KiwiSDR/blob/master/rx/csdr/ima_adpcm.cpp)
`[documentation]` The predictor is only the previous output, so it is not a
noise-shaping coder. When the step is too small the error is slope overload;
otherwise it is granular.

**Published measurements are sparse.** An [online codec
survey](https://baudline.com/solutions/codec/index.html) using a full-scale
302 Hz sine reports that ordinary 4-bit ADPCM codecs have about 1.8 fewer
effective bits than Microsoft's variant. `[measured]` A [telephone-testing
patent](https://patentimages.storage.googleapis.com/8a/50/cc/deba76cca3c923/US4768203.pdf)
gives about 23 dB signal-to-noise ratio for 4-bit telephone ADPCM on a 21-tone,
noise-like signal, against 33–36 dB for 8-bit PCM. `[documentation]` That is a
different algorithm. No published measurement of IMA ADPCM with a weak tone
beside a strong line was found.

This review therefore simulated the published recurrence at 12 kHz with noise
from 300 to 2,700 Hz and one steady line. `[simulated]`, calc C

| Line relative to noise in 2,400 Hz | Line at | Codec S/N | Error density relative to noise density | Loss to a weak tone |
|---:|---:|---:|---:|---:|
| none | — | 20.6 dB | −25 dB | 0.01 dB |
| 0 dB | 1,500 Hz | 21.1 dB | −22 dB | 0.03 dB |
| +10 dB | 1,500 Hz | 22.3 dB | −16 dB | 0.1 dB |
| +20 dB | 700 Hz | 28.6 dB | −13 dB | 0.2 dB |
| +20 dB | 1,500 Hz | 22.6 dB | −6.5 dB | 0.9 dB |
| +20 dB | 2,300 Hz | 19.3 dB | −3 dB | 1.7 dB |
| +30 dB | 1,500 Hz | 23.0 dB | +3 to +5 dB | 5 dB |
| +40 dB | 700 Hz | 29.3 dB | +6 dB | 7 dB |
| +40 dB | 1,500 Hz | 22.8 dB | +12 to +17 dB | 14 dB |
| +40 dB | 2,300 Hz | 19.4 dB | +15 to +16 dB | 16 dB |

What the table shows:

- The error follows the **total** power, about 19 to 29 dB below it. Higher
  line frequencies are worse because successive samples differ more.
- The error is nearly flat for lines up to +20 dB. At +30 dB and above it is
  uneven, so it also has structure of its own.
- With noise alone the ratio stayed at 20.6 dB for levels from 20 to 10,000
  counts, so the level sent to the codec hardly matters.

**Rule of thumb** `[derived]`: the codec costs about 1 dB when the line is
20 dB above all passband noise. That line would stand about 40 dB above the mean
bin of a 64 ms Hann transform.

### 3.4 Applied to the JO-97 line

| Observation | C/N₀ of the line | Line relative to noise in 2,400 Hz | Total power rise |
|---|---:|---:|---:|
| 29–30 dB above the median, 0.5 s Hann (field table) | 33 dB-Hz | −1 dB | 2.5 dB |
| 25 dB above the typical bin, 64 ms (brief) | 37 dB-Hz | +3 dB | 5.0 dB |

`[derived]`, calc B, taking the median of noise-only bins as ln 2 times their
mean. The two differ by 4 dB; line broadening, retunes inside the longer window
or a strengthening line could explain that.

At this strength gain control reduces the level by only 2.5 to 5 dB and the
codec and gain control together cost about 0.1 dB. Overload of the audio path
is ruled out as the main cause **for that recording**. What remains is that
about half the passband power sat in one or two bins. That is a problem for a
detector that normalises by total power or searches millions of hypotheses.
`[review inference]`

## 4. Gain control in the radio

**IC-7100 structure.** Two loops. The first watches the 36 kHz intermediate
frequency at the converter and prevents overload. The second is inside the DSP.
The manual notch is inside the loop and removes a carrier before it can reduce
the gain. The automatic notch comes after, so a carrier it removes still
reduces the gain.
[Farson, IC-7100](https://www.qsl.net/ab4oj/icom/ic7100/7100notes.pdf)
`[measured]`/`[operator report]`

**Times.** SSB defaults are 0.3 s fast, 2.0 s medium and 6.0 s slow, adjustable
from 0.1 to 6.0 s or off. The manual recommends OFF when strong bursts hide a
weak signal. `[documentation]` The gain-control threshold was −95 dBm at 14 MHz
with the preamplifier off, about 28 dB above the noise floor in 2.4 kHz.
`[measured]` So with a quiet antenna and no preamplifier, noise alone does not
move the gain, and a line at the strength in section 3.4 would hardly do so.
`[review inference]`

**AGC off is not a full escape.** The ARRL laboratory noted during blocking
tests that strong nearby signals quieted the receiver even with AGC off, and
suggested the DSP implementation as a cause.
[QST product review, July 2014](https://www.randl.com/rev/icom/ic7100.pdf),
archive copy `[measured]` The first loop protecting the converter would explain
it. `[review inference]`

**What gain control does to a weak tone.**

| Situation | Effect | Basis |
|---|---|---|
| One steady line | Tone and noise fall together; S/N unchanged unless later noise matters | `[derived]` |
| Line plus weak tone, beat faster than the loop | Under 0.2 dB suppression for beats of 50 Hz and more, even with a 50 ms decay | `[simulated]`, calc E1 |
| Beat slower than the loop | Up to 4.6 dB suppression at a 2 Hz beat with 50 ms decay, plus a mirror line | `[simulated]` |
| Pulsed or keyed strong signal | Gain drops at once and recovers over the decay time | manual; `[documentation]` |

Tones on a 31.25 or 62.5 Hz grid seldom sit within 10 Hz of a line, so the
limiter-like effect is small. The pulsed case is the serious one. If gain swings
by D dB during recovery and looks are summed without correction, strong-gain
looks dominate. The resulting loss is about 0.3 dB for a 6 dB swing, 0.7 dB for
10 dB, 1.9 dB for 20 dB and 2.7 dB for 30 dB. `[derived]`, calc E2 for a gain
linear in dB and many noncoherent looks. Scaling each look by its local noise
level removes this loss; scaling by *total* power reintroduces it through the
interferer. `[review inference]`

**Published advice differs slightly.** The
[WSJT-X user guide](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.6.1.html)
says it is usually best to turn AGC off or reduce RF gain, and to set receiver
noise near 30 dB on its meter. `[documentation]`
[Bob Atkins, KA1GT](https://bobatkins.com/radio/q65_SNR_DSP.html) says turning it
off never hurts but does not really matter for decoding sensitivity.
`[operator report]` Section 3.2 reconciles them: for steady signals it matters
little, for strong or pulsed ones it can.

No controlled measurement of weak-signal decoding with gain control on and off
beside a strong carrier was found.

## 5. What no later filter can remove

### 5.1 Reciprocal mixing

Noise around the receiver's own oscillator is copied onto every strong signal.
For the IC-7100, one unit, 500 Hz bandwidth, preamplifier off: `[measured]`

| Offset | 14.1 MHz | 144.1 MHz | 432.1 MHz | Oscillator noise at 144 MHz `[derived]` |
|---:|---:|---:|---:|---:|
| 2 kHz | 85 dB | 73 dB | 71 dB | −100 dBc/Hz |
| 5 kHz | 88 dB | 77 dB | 79 dB | −104 dBc/Hz |
| 10 kHz | 93 dB | 83 dB | 85 dB | −110 dBc/Hz |
| 20 kHz | 103 dB | 89 dB | 90 dB | −116 dBc/Hz |

ARRL measured 103, 85 and 84 dB at 20, 5 and 2 kHz on 14 MHz for another unit,
and remarked that serious VHF/UHF weak-signal operators will want better phase
noise. `[measured]` The conversion subtracts 27 dB for bandwidth.

- A **weak** line cannot matter this way. A line at 37 dB-Hz carries noise
  about 63 dB below the receiver's at 2 kHz. Its visible skirts in a transform
  come from the window, not the oscillator. `[derived]`
- A **strong neighbour** can. At 20 kHz offset, a carrier of −53 dBm equals the
  receiver's own noise density. A −33 dBm carrier would raise the floor by about
  20 dB. `[derived]`, calc F, assuming the preamplifier-on noise figure of
  4.7 dB and unchanged oscillator noise.

That added noise is flat over a 2 kHz passband and looks like an ordinary weak
signal problem. Only filtering before the mixer, attenuation of the neighbour or
a different dial choice helps. No figure below 2 kHz offset was found.

### 5.2 Blocking, intermodulation and images

- **Blocking gain compression:** 127–128 dB at 20 kHz and 93–97 dB at 5 and
  2 kHz on 144 and 432 MHz (ARRL). `[measured]`
- **Third-order range on 144 MHz:** 82 dB at 20 kHz, 67 dB at 5 kHz and 65 dB at
  2 kHz with preamplifier off (Farson, phase-noise limited except at 5 kHz);
  88 dB at 20 kHz (ARRL). `[measured]`
- **In-band products:** −79 dBc for two −63 dBm tones 200 Hz apart, 10 MHz
  (Farson). `[measured]` The audio chain is linear enough that lines of the
  strength seen on JO-97 cannot create significant products among wanted tones.
  `[review inference]`
- **First image:** 72–74 dB on 144 MHz. **First-IF leakage:** 47–48 dB.
  `[measured]`

A single line has no intermodulation products. Two lines do, at 2f₁−f₂ and
2f₂−f₁, and these keep a fixed spacing. A filter that removes the parents
after the nonlinearity leaves the products. `[derived]`

## 6. Limiting and sharing in a relay

### 6.1 The theorems

- **One signal in Gaussian noise.** A band-pass limiter changes the
  signal-to-noise ratio by a factor from π/4 (−1.05 dB) at low ratio to 2
  (+3 dB) at high ratio. W. B. Davenport, *J. Appl. Phys.* 24, 720–727 (1953),
  second-hand through
  [Lesh, JPL TR 32-1589, 1973](https://ntrs.nasa.gov/api/citations/19730023390/downloads/19730023390.pdf)
  and Gyi (below). `[proven]`
- **Weak signal under any interference.** The greatest possible loss is 6 dB and
  occurs for constant-amplitude interference. Against noise, in a wideband
  correlator, it is 0.6 to 1.0 dB, the larger value when the signal bandwidth
  exceeds about three times the noise bandwidth. C. R. Cahn, *IRE Trans. Inf.
  Theory* 7, 39–43 (1961),
  [abstract only](https://manuscript.isc.ac/Inventory/49/946049.htm).
  `[proven]`
- **Two signals in noise.** Suppression vanishes at low input ratio and is
  greatest at high ratio with unequal signals. J. J. Jones, *IEEE Trans. Inf.
  Theory* 9, 34–42 (1963),
  [abstract only](https://manuscript.isc.ac/Inventory/49/947839.htm). `[proven]`
- **Many signals in noise.** When one strong signal controls the limiter, every
  weak signal loses 6 dB relative to it, but **3 dB relative to noise**. The
  strong one gains 3 dB relative to noise. When noise controls the limiter,
  there is no relative suppression and every signal loses about 1 dB. With two
  strong signals beating, or when the strong signal is itself below the noise,
  weak signals can be boosted instead. Maung Gyi,
  [Stanford SEL-65-056, 1965](https://apps.dtic.mil/sti/pdfs/AD0471559.pdf),
  pp. 33–39 and 50–52, opened through an archive copy. `[proven]`, with
  computed tables

Direct calculation agrees. `[derived]`/`[simulated]`, calc D

| Strong over weak at the input | Extra suppression of the weak tone |
|---:|---:|
| 0 dB | 0 dB |
| 3 dB | 4.1 dB |
| 6 dB | 5.1 dB |
| 10 dB | 5.7 dB |
| 20 dB | 6.0 dB |

| Line over total noise | Weak-tone S/N₀ change through a hard limiter |
|---:|---:|
| none | −1.0 dB |
| 0 dB | −1.7 dB |
| +10 dB | −3.0 dB |
| +20 dB | −3.3 dB |

(±0.3 dB, single runs; theory gives −1.05 and −3.01 dB at the ends.)

**Where the lost power goes.** Half the weak tone's remaining power appears as a
mirror tone on the other side of the strong one, at 2f₁−f₂, nearly equal in
strength. [Microwave Journal, February 2003](https://www.microwavejournal.com/articles/3596-overcoming-hard-limiter-suppression)
shows that combining both can recover the loss in some cases. `[derived]` That
needs a coherent reference to the strong signal. The mirror also puts energy on
grid positions that nobody transmitted. `[review inference]`

### 6.2 A linear transponder with gain control

- **Slow gain control does not cause limiter suppression.** With a 2 s decay,
  the simulated extra suppression was 0.12 dB at a 2 Hz beat and nil above
  10 Hz. `[simulated]`, calc E1 FUNcube-1 is recorded as having more than 40 dB
  of control and about two seconds of decay in
  [relay-envelope.md](../../../satellite/Astra-6.3/relay-envelope.md).
- **It does cause sharing.** A strong user reduces everyone's gain by the same
  amount. If noise received by the satellite dominates at the ground, the weak
  user's ratio is unchanged. If ground noise dominates, the weak user loses the
  full reduction in dB. `[derived]`
- **Limiting in the final amplifier adds suppression on top**, up to 6 dB
  relative to the strong user, or 3 dB relative to relayed noise.

So the cost depends on which noise dominates at the ground. The effect cannot be
undone there. A strong steady user and a strong **keyed** user differ: the
second leaves gain steps lasting about the decay time, which look like fading of
the wanted tones and the noise together. `[review inference]` No measurement of
these transfer curves for RS-44, JO-97 or TO-108 was found.

## 7. Passband shape and the radio's own processing

**Shape.** The IC-7100's 2.4 kHz filter in SHARP measured flat within 0.2 dB
from 300 to 1,000 Hz, −0.8 dB at 2,000, −1.4 at 2,500, −2 at 2,700 and −22 dB at
2,800 Hz. SOFT was −5.3 dB at 300 and −7.5 dB at 2,700 Hz.
(Farson, table 7) `[measured]` Tones in a SOFT passband thus differ by up to
7 dB in level, noise included. Edges create a sloping noise floor that a single
passband-wide noise estimate would misjudge. No group-delay measurement was
found.

**Radio functions.**

| Function | Measured or documented behaviour | Risk to hopped weak tones |
|---|---|---|
| Manual notch | 60–74 dB deep; 67, 90 or 121 Hz wide at −6 dB (Farson) | Removes 1–2 of 32 positions at 62.5 Hz spacing, or 2–4 at 31.25 Hz: 3–12% of the message energy, 0.15–0.6 dB `[derived]` |
| Automatic notch | ARRL 50 dB, 100 ms attack; Icom specifies more than 30 dB | May attack a wanted tone held longer than 100 ms: up to 69% of a 320 ms tone and 92% of a 1.28 s tone `[derived]`, if it locks on |
| Noise reduction | 8 dB SINAD gain (Farson), 10 dB (ARRL) on tones above the noise; manual warns of masking and distortion | Nonlinear; no decoding gain found |
| Noise blanker | Suppressed 12.5–95 ns pulses before the gain control (Farson); manual warns of distortion with strong signals or non-pulse noise | Useful for impulses, harmful beside strong signals |
| Twin passband tuning, narrow filters | — | Removes tones and noise reference |

Whether the automatic notch locks on to a tone that is below the noise in its
own bin is unknown; strong tones are the likelier victims. `[review inference]`

**Advice for weak-signal software.**

- Joe Taylor, K1JT, wrote on 10 December 2023: "Do NOT use 'noise reduction'
  features". He advised at least about 2.5 kHz of bandwidth, preferably 4 to
  5 kHz, and accepted the radio's blanker for impulsive noise.
  [wsjt-devel](https://mail-archive.com/wsjt-devel@lists.sourceforge.net/msg26910.html)
  `[documentation]`
- KA1GT and DL3WDG compared Q65 recordings with noise reduction on and off and
  degraded both equally. The displayed signal-to-noise ratio rose; the decoding
  threshold did not change.
  [Atkins](https://bobatkins.com/radio/q65_SNR_DSP.html) `[operator report]` of
  a measurement; no sample size given.
- In the same 2023 thread a 6 m operator asked whether a notch on one strong
  birdie would help because strong signals reduce gain. A 2 m operator reported
  success with a 75 Hz notch placed near a weak signal and agreed he had no
  comparison data. `[operator report]`

A better displayed ratio is not a better decode. Any filter should be judged on
completed messages and false completions. `[review inference]`

The satellite profile already switches off the blanker, noise reduction and both
notches; see [ic-7100.md](../../../satellite/Astra-6.3/ic-7100.md). That is
consistent with this evidence, except that a **manual** notch on one known
steady line is the only control here that acts before the gain control.

## 8. Hum, ground loops and USB audio

**Mains.** Jim Brown (K9YC) measured −34.3 dBu (16 mV) between two outlets in
his station, with peaks at 60, 120, 180, 300 and 540 Hz, and 49 dB less after
bonding the equipment. Three-phase loads favour multiples of the third harmonic:
180, 360, 540 Hz.
[Ham Interfacing](http://k9yc.com/HamInterfacing.pdf), slides 28–35 and 72–73
`[measured]` These are fixed in audio, exact multiples of 50 or 60 Hz, and
strongest below about 600 Hz. With digital USB audio from the radio this path is
largely avoided. `[review inference]`

Supply ripple can also modulate an oscillator and put 100 or 120 Hz sidebands on
every carrier. `[from memory, unverified]`

**USB.** Full-speed USB sends a frame every 1 ms and high speed every 125 µs.
The IC-7100's PCM2901-family codec is a full-speed device.
[TI data sheet](https://www.ti.com/lit/ds/symlink/pcm2901.pdf)
`[documentation]`

- A 1 kHz tone with harmonics at 2 and 3 kHz is therefore possible inside the
  tone range. The only accounts found were forum posts; one 1 kHz tone vanished
  when a parallel ground was added. `[operator report]`, from a search summary
- An 8 kHz tone lies outside a 3 kHz passband and matters only through poor
  resampling. No source measuring it was found.
- Either would be fixed in audio and identical on every band.

**Resolution.** The codec's input has a typical 89 dB (minimum 81 dB) A-weighted
signal-to-noise ratio. `[documentation]` With receiver noise at −40 dBFS in
2,400 Hz, noise density is 68 dB above 16-bit rounding and 58 dB above that
codec. A steady line would clip at 37 dB above total noise. At −20 dBFS it would
clip at only 17 dB above. `[derived]`, calc G So sixteen bits are ample, and
**too high** an audio level is the more likely mistake.

## 9. What the evidence favours or rules out

All `[review inference]`, with the conditions shown. No filter is proposed here.

1. **Favours removing lines after capture, before the search**, for lines up to
   about 20 dB above total passband noise. The information is still intact
   there, even through a web receiver's gain control and codec.
2. **Above about 25–30 dB, a later filter is only partial.** The codec or
   limiter has spread damage over the whole band. An uncompressed stream, a
   manual notch ahead of the gain control or a different receiver is needed.
3. **Rules out "it stays fixed when I tune" as proof of a real signal** on a web
   receiver. A filter should not depend on knowing the origin.
4. **Favours a filter that tolerates several kinds of line:** clean, warbling,
   fluctuating, combs, and noise bands kilohertz wide. One narrow notch does not
   cover the birdies actually measured.
5. **Favours estimating in more than one frame of reference:** raw audio for
   audio-stage tones, ground frequency for hardware spurs and real carriers.
   Both slide after Doppler correction, at different rates.
6. **Warns against normalising by total power** when lines or gain steps are
   present; local noise is the safer reference.
7. **Warns against persistence rules on long-hold profiles.** A wanted tone held
   for seconds has the same description as a steady birdie. Nothing in this
   evidence separates them without the schedule.
8. **Expect mirror tones** at 2f₁−f₂ if anything limits. They follow the wanted
   tone in reverse and may survive removal of the strong line.
9. **Steps in level** affecting tones and noise together point to gain control
   or relay sharing. They are not evidence of quiet.

Other explanations and better treatments may exist. These points rest on a few
units, published code and simple simulations.

## 10. What this review does not establish

- The source of the JO-97, TO-108 or any other recorded line.
- Whether the operator's IC-7100 has birdies in the satellite bands.
- How any birdie varies with temperature, time or unit. Each table is one unit.
- Behaviour of the OpenWebRX+ fork, or of any site's actual settings.
- Codec and gain-control losses on real recordings. The simulations use steady
  lines, Gaussian noise and 5 s of audio, not pulses or fading.
- The transfer curve, limiting or gain-control law of any current satellite
  except as second-hand notes.
- Any improvement in completed messages from any setting discussed here.

## 11. Searches not run

All 15 budgeted searches were used. Not searched: RSGB (Peter Hart) receiver
reviews by name; owner reports of IC-7100 birdies on 2 m and 70 cm in Japanese
or German; phase noise of RTL-SDR and Airspy tuners; ITU or ETSI limits on
receiver spurious responses; measured group delay of SSB filters; soft-limiter
results after 1973; hum sidebands on oscillators; automatic-notch algorithms and
their convergence on weak tones.

## 12. Sources named but not opened

- Davenport 1953: second-hand. Cahn 1961 and Jones 1963: abstracts only.
- N. M. Blachman's limiter papers: named in the scope, not found by the
  searches.
- P. D. Shaft, "Limiting of several signals": named in a query, not found.
- DTIC AD0699887 (Woerrlein) and ADA214546 (limiters): seen only in search
  summaries; downloads were refused.
- Sherwood Engineering's [receiver table](http://www.sherweng.com/table.html):
  opened. It lists the IC-9100 and IC-9700; a text search found no IC-7100.
- Apache Labs forum thread on blankers distorting FT8: search summary only.
- Diyaudio post on the 1 kHz tone: search summary only.
- The AN-1396, MT-085, ARRL IC-7100 and Stanford reports, the IC-7100 service
  manual and the tutorial section 4 were read as archive copies because the
  original sites refused or timed out. The links above are the originals.

## 13. Contradictions and doubts

**Between sources**

- IC-7100 image rejection on 432 MHz: Farson 105 dB, ARRL more than 142 dB.
- Third-order range on 144 MHz at 20 kHz: Farson 82 dB, ARRL 88 dB.
- Automatic notch: Icom more than 30 dB, ARRL 50 dB.
- Blankers: K1JT and KA1GT accept them; an FT8 user reports heavy distortion.
  Strong signals in the passband probably explain the difference.
- AGC off: recommended by the WSJT-X guide; of little consequence for decoding
  according to KA1GT.
- Schiffhauer calls birdies irrelevant. That holds on HF under band noise, not
  shown at VHF or UHF.

**With the brief and the field notes**

- The brief says the line was about 25 dB above a typical 64 ms bin. That is
  correct arithmetic but easy to misread as overwhelming. It is roughly **equal
  to the total passband noise**.
- The scope's "6 dB suppression for one strong tone" is right relative to the
  strong tone. Relative to noise in the same limiter it is 3 dB.
- The field note says a fixed audio artifact stays in the same audio bin through
  dial changes, and treats fixed ground frequency as separating the cases. On a
  web receiver, tuner, clock and converter artifacts also keep a fixed ground
  frequency. The note's statement that receiver artifacts remain possible is
  correct and should be kept.
- The brief describes the input as coming from an IC-7100 or web receivers. The
  recordings behind its strongest example came from a web receiver, so they say
  nothing about the IC-7100's own birdies.

**About this review's own numbers**

- Limiter and gain-control figures are for ideal rules. Real amplifiers also
  shift phase with amplitude.
- The 3.072 MHz comb match is strong for the IC-705 (10 of 20). For the IC-9700
  it rests on two of eight entries.

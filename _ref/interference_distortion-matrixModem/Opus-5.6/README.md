# Interference and distortion ahead of Matrix Modem FSK

27 December 2026 · research pass · Opus 5.6

**The sensitivity lost beside the recorded lines comes from how one strong line
distorts the receiver's scoring, not from low-precision arithmetic. The receiver
already contains an automatic background estimate. Once the live JO-97 recording
was centred and timed offline, that estimate decoded it with no added filter. The
field replay used search settings that switch it off. A more general automatic
front end looks plausible, as several small stages rather than one filter. It has
not been built or proven.**

Interference was not the only obstacle on JO-97. Its signal lay 1,668 Hz from the
predicted frequency, and the search reached ±435 Hz. Without that correction the
best unfiltered setting here found nothing.

Nothing here changes the modem. The possible implementations are options, and
better ones may well be found.

## The question

The operator reported that live Matrix Modem FSK satellite reception needed extra
filtering, suspected overwhelmed low-precision arithmetic among other causes, and
asked for research on the whole phenomenon, from moderate to worst case. The aim
is an all-purpose filter that automatically removes natural noise and common
unintended interference, such as birdies and power supplies, before the expensive
search. It must keep low-precision arithmetic usable.
[Note 10](10-the-problem-and-the-present-receiver.md) quotes the request.

## What was found

**About the live losses**

1. **One line was enough.** Beside the recorded New Mexico line, the native
   receiver needed 14 to 18 dB more signal than in white noise. It ran in FP32.
2. **The mechanism is statistical.** The line enlarges the divisor of every word
   score. A one-line formula predicts the loss from synthetic lines within about
   1 dB, and is consistent with the recorded one.
3. **The existing `SatelliteFloor` estimate recovers the live JO-97 message**,
   once it is centred, with a score of 21.3 against a cutoff of 9.25. It needs
   six search windows, satellite tracking and at least 20 looks per tone. The
   field replay's cutoffs match a one-window search. TO-108 and SO-131 profiles
   have too few looks to use it at all.
4. **The line was not a clean carrier.** It was steady on average, but 20 to 30 Hz
   wide, and it forgot its phase within 16 to 32 ms. Subtracting a fitted sine
   would not have worked. Its source is unknown.

**About interference in general**

5. **There is no single kind.** It can be a line, a wide or sliding line, a comb,
   pulses, bursts, chirps, a changing floor or plain noise. The structure decides
   the treatment.
6. **"Steady and not on our grid" is not a safe rule.** Many power supplies
   drift. Olivia, MFSK16 and FT8 share the modem's spacings or rates. A long-held
   wanted tone is itself a steady line.
7. **Some interference cannot be filtered**: even noise such as VDSL or solar
   noise, overload in the radio, and a line on a tone held as long as the
   filter's memory.

**About a filter**

8. **Published systems use several stages, never one.** They look for lines in the
   frame where the lines are steady, and test with injected signals.
9. **Low precision is worth keeping.** Its limits are predictable, and removing
   strong lines and pulses first, in FP32, keeps even short formats inside them.
10. **Filters are not free.** Those run in front of the receiver cost 0 to 2.2 dB
    on a quiet channel. In a separate calculation, two simple line filters cost
    10 to 11 dB on clean 10 s tones.

## Reading order

| Note | What it answers |
|---|---|
| [10 The problem and the present receiver](10-the-problem-and-the-present-receiver.md) | What was asked, what the code does, how one line spoils a word |
| [20 Natural noise and signals](20-natural-noise-and-signals.md) | Lightning, the Sun, aurora, natural lines, static |
| [30 Man-made emissions and other users](30-man-made-emissions-and-other-users.md) | Lighting, supplies, solar, power lines, VDSL, computers, other modes |
| [40 Receiver-made spurs and distortion](40-receiver-made-spurs-and-distortion.md) | Birdies, gain control, overload, web audio, relays, the radio's controls |
| [50 Field evidence](50-field-evidence.md) | New measurements on the live recordings and the native receiver |
| [60 Situations, moderate to worst](60-situations-moderate-to-worst.md) | Every structure side by side, and a ladder of severity |
| [70 What theory supports](70-what-theory-supports.md) | What can be recovered, by which rule, and what cannot |
| [75 Low-precision arithmetic](75-low-precision-arithmetic.md) | Where each number format gives out beside interference |
| [80 Fielded practice](80-fielded-practice.md) | What other fields do and what went wrong |
| [90 Possible implementations](90-possible-implementations.md) | Ten options, with evidence for and against, and how to test one |

With ten minutes, read note 50's short answer, note 60's tables and note 90.

Supporting material: [measurements](measurements/README.md) ·
[calculations](calc/README.md) · [evidence reviews and sources](reviews/README.md)

## How far to trust this

| Part | Strength |
|---|---|
| The cause of the JO-97 loss | Good. Formula, injected tests, live replay and controls agree. One line at one site |
| That `SatelliteFloor` would help other live messages | Limited. One live message here, one RS-44 case before |
| Literature on lines, pulses and robust detection | Good on theory. Many classic papers were available only as abstracts, and each review marks them |
| Severity of real interference near 145 and 435 MHz | Weak. No survey of line density was found |
| HF, storms, arcing power lines | Literature and calculation only. No such recording was tested |
| Every option in note 90 | Partial. No complete chain has run in the receiver on real interference |

## Most useful next evidence

1. The same with-and-without comparison of `SatelliteFloor` on other live
   messages, and with 4 and 10 looks per tone.
2. A dummy-load sweep of the station's own radio, to list its birdies.
3. Recordings with several strong HF stations, an arcing line and a storm, kept
   unseen while any filter is designed.

## Related research

- [Interference during the JO-97 pass](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/interference.md),
  the field study this pass builds on
- [Over-the-horizon radar and interference tolerance](../../algorithms-matrixModem/Fable-5.2/othr-and-interference-tolerance.md)
- [Interruption tolerance and interleaving](../../interleaving-matrixModem/Fable-5.2/README.md)
- [HF background estimate](../../satellite/Astra-6.3/hf-background.md)

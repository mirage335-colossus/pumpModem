# Situations from moderate to worst

26 December 2026 · research note · synthesis of notes 20 to 50

**The causes found that last longer than a tone mostly remove a few
long, contiguous stretches of seconds to minutes, not many short
scattered ones** `[review inference]`. Scintillation and a fast tumble
are the exceptions. Losses begin at moments unrelated to the message.
Their lengths have heavy tails, and no source bounds the longest. Their
depth runs from a few decibels to complete loss. The share of a
satellite pass they remove is often above one half. The share of a
message depends on its length (section 5.1).

The other main points:

- **Every situation the operator named is supported by evidence as a real
  kind of loss, with one correction.** "Atmospheric turbulence interacting
  with vegetation" is supported as wind moving vegetation. Clear-air
  turbulence itself was 0.2 dB or less at 400 MHz above 2° elevation in
  the one measurement found.
- **A quiet frequency does not prevent any of these losses.** None of the
  situations the operator named depends on another transmitter. Noise
  and other signals are a further cause on top.
- **Most of the causes found fall between the length of a stripe and the
  length of a message** `[review inference]`. That is the range in which
  a layout decides whether a loss is shared by all words or taken whole
  by some.
- **Some losses no layout can cover**: any loss that takes more than the
  margin's share of the whole message. Most of a pass after a
  transponder stops, a band that closes and a terminal that stays in a
  shadow are of that kind. Only more time on the air, or another time,
  answers them.
- **Very little of this is measured at the modem's frequencies and
  geometry.** Most blockage statistics come from vehicles at 860 MHz and
  above. The searches run found no published fade statistics for the
  relay that failed on the air.

Each cause is treated in full in its topic note. This note sets them side
by side.

## 1. How to read this note

**Sources.** BS is the [blockage review][bs] and BE the
[building-entry review][be], which [note 20][n20] writes up. VW is the
[vegetation review][vw], written up in [note 30][n30]. SP is the
[satellite-path review][sp], written up in [note 40][n40]. HT is the
[HF and terrestrial review][ht], written up in [note 50][n50]. MEAS is
the [fade record][meas] of this pass, RC the [repository review][rc] and
CALC the [calculations][calc].

**Labels** are those of the reviews: `[measured]`, `[derived]`,
`[modelled]`, `[standard]`, `[operator report]`, `[documentation]`,
`[review inference]`. A duration in seconds obtained by converting a
measured distance at an assumed speed is `[derived]`, not measured.
*Derived here* marks arithmetic done in this note.

**Three numbers describe a loss**: how deep it is in decibels, how long
one loss lasts, and what share of the message's time it removes. A fourth
matters for layouts: whether it repeats at a regular interval.

**Moderate, severe and worst** are used here by what the loss does to a
message, not by how rare it is:

| Grade | Meaning |
|---|---|
| Moderate | The loss removes less than half of the message's energy, so 3 dB of margin would cover it if every word shared it |
| Severe | The loss removes between half and 95 % of the energy, so 3 to 13 dB of margin would cover it if every word shared it |
| Worst | The loss removes more than any margin in use covers, wherever in the message it falls. No arrangement of the message covers it |

**A grade is therefore a property of a loss and a message together.** The
same fade is moderate for a long message and worst for a short one. Each
table in sections 3.1 to 3.3 states the case it grades. The grade says
nothing about what the present layout delivers. The message of
24 December arrived about 3 dB below the level of its own strong words,
on the line between moderate and severe, and was rendered as two
characters ([note 10 §8][n10]). The late start of 26 December took a
tenth of that message's tones, which is moderate, and cost a word.

Sections 3.4 to 3.6 do not follow this convention, because their sources
give depths and lengths without a message to set them against. Each says
what it orders by.

**Terms.** Tone, look, stripe, group, width and margin are defined in
[note 10 §1][n10]. Rayleigh fading is the spread of level when many
reflected paths add with random phase. Doppler spread is how fast such a
path changes, in hertz. A two-ray null is the beat of two paths. A
Faraday null is a fade from the turning of polarisation in the
ionosphere. A knife edge is the model of diffraction over one sharp
ridge. RS-44, TO-108, AO-7, AO-73 and JO-97 are amateur satellites.
Swarm is a commercial message service by satellite.

The reviews each used their own convention, by rarity or by construction
type. Their figures are quoted with their conditions.

**The scales of the layout** ([note 10 §3][n10]) decide what a loss of a
given length does:

| Length of the loss | Effect on a word |
|---|---|
| Much shorter than a look | Uniform attenuation. The margin covers it. A loss that covers part of one coherent look costs twice its decibels in that look ([note 10 §3.1][n10]) |
| Between a tone and a stripe | Tones are lost in a scattered pattern. Words differ by chance, more so with few tones per word |
| Between a stripe and a group | Every word of the group loses the same share |
| Longer than a group | Whole words are lost |
| Longer than what remains of the message | Nothing sent later arrives |

A tone lasts 16 ms to 1.28 s on the profiles in use, and thousands of
seconds below 9 kHz. A stripe at width seven lasts 0.1 to 9 s. A group
spans its width times its word: 35 s for seven 5 s words and 143 s for
seven 20.48 s words. The largest spans the profiles allow are 143, 287,
573 or 1,024 s.

These are the scales of the present layout, and the sections below sort
losses by them. A wider layout would have a longer stripe: 20 s for 16
words of 1.28 s tones and 82 s for 64. Losses of tens of seconds, which
section 2.3 treats as shared evenly, would then fall on scattered single
tones of long-tone words ([note 90 §5.2][n90]).

## 2. Losses by their length

Lengths are of one loss. The share of time is given where a source
supports one. Every figure keeps the frequency and geometry at which it
was obtained.

### 2.1 Shorter than a tone, or about a tone: milliseconds to tenths of a second

| Cause | Length of one loss | Depth and share | Evidence |
|---|---|---|---|
| Ionospheric scintillation, single fades | 13 to 470 ms below −10 dB; 0.1 to 5 s apart | 10 dB and more; 9.5 % of time more than 10 dB down inside a patch | `[derived]`; one pass `[measured]` (SP §6.1, §8) |
| HF fading at 1 to 10 Hz Doppler spread | 19 to 190 ms average at −10 dB | 9.5 % of time below −10 dB | `[derived]` from the Rayleigh model (HT §2) |
| Walking through multipath, 435 MHz | 0.07 to 0.2 s; gaps 0.3 to 0.7 s | Rayleigh at worst: 39 % of time below −3 dB, 9.5 % below −10 dB | `[derived]` (VW §9) |
| Indoor nulls while walking | 0.06 to 0.09 s at 435 MHz, 0.18 to 0.27 s at 145 MHz; one every 0.23 to 1.0 s | 20 to 40 dB | Spacing `[derived]`, length `[modelled]`, depth `[measured]` at 88 MHz and read from a plot (BE §11.2) |
| Wind moving foliage | Tenths of a second, inferred from fading at 1 to 2 Hz; no measured distribution of fade length was found at any frequency | 0.4 to 2 dB at 1 % of time in light wind at 220 MHz; near Rayleigh in a storm at 240 MHz | Rates `[measured]`; depths `[derived]`; lengths `[review inference]` (VW §9, §11) |
| Tree shadow from a vehicle | 9 to 16 ms median below a 5 dB threshold | Several decibels | `[derived]` at 50 and 90 km/h from a 0.22 m median fitted to measurements at 1.5 GHz (BS §4.3) |

**Scintillation fades and HF fading at 10 Hz of spread are short against
every word.** A word of seconds holds tens to hundreds of them and
averages them. They are the easy part (SP §9 item 6). The other rows are
not all short against a short word:

- At 1 Hz of spread a 5 s word spans five reciprocal spreads, where
  staying within 3 dB of the mean in 99 % of cases needs 8.4 (HT §2.3).
- A walker at 145 MHz crosses about six independent cells in 5 s
  (VW §10).
- Indoors at 145 MHz a null comes every 0.7 to 1.0 s (BE §11.2).

A long tone is not a special case here. A 1.28 s tone of the flown
waveform is 40 looks of 32 ms, so a fade of tenths of a second covers
whole looks and costs about its share. Only a change of level inside one
look costs double its decibels ([note 10 §3.1][n10]).

### 2.2 Between a tone and a stripe: tenths of a second to about ten seconds

| Cause | Length of one loss | Time between | Depth and share | Evidence |
|---|---|---|---|---|
| Fast tumble of a small satellite | 0.2 to 0.5 s below −10 dB | 1 to 2.5 s; near-periodic, rate drifts over months | 20 % of time more than 10 dB down; mean −3 dB | Periods `[documentation]`; rest `[derived]` (SP §8) |
| Gated transponder (TO-108) | About 5 s | About 2 s of signal; described as regular | Complete; 71 % of time | `[documentation]`; share `[derived]` (SP §8) |
| Walking through multipath, 145 MHz | 0.2 to 0.6 s | 1 to 2 s | Rayleigh at worst | `[derived]` (VW §9) |
| Fine fades on a tree-lined road, on foot | 0.15 to 0.22 s median, 2.5 to 3.7 s at 1 in 100 | Median clear interval 0.12 to 0.22 s | 5.9 to 36 % of distance deeper than 5 dB | Distances `[measured]` at 1.5 GHz from a vehicle, 51° elevation, 5 dB threshold; times `[derived]`. This is the fine structure inside a shadowed stretch, not the length of a blocked state. Scaled with wavelength the median is 0.6 s at 435 MHz and 1.8 s at 145 MHz, and the 1-in-100 value 10 s and 31 s; the scaling is untested (BS §4.3; VW §7.3) |
| HF fading at 0.1 to 1 Hz spread | 0.19 to 1.9 s average; 1 in 100 lasts 3.9 times longer | Random | 9.5 % of time below −10 dB | `[derived]` from the model (HT §2) |
| Walking through multipath at 14 MHz | 2 to 6 s | 10 to 20 s | Rayleigh at worst | `[derived]` (VW §9) |
| Lightning bursts | Under 2 s | Irregular | Raises a two-minute noise average by 5 to 30 dB | `[measured]` at ELF (HT §5.3) |
| Stronger users of a shared transponder | 5.04 s, 12.64 s, voice overs: the lengths of other users' transmissions | 7.5 s and 15 s sequences | Not measured on any transponder | Mechanism `[documentation]`; `[operator report]` (SP §3.6, §8) |
| Radar and other bursts on HF | 2.5 to 10 s, or persistent for hours | Irregular. The regular part is the radar's sweep, 7 to 83 times a second | Not a loss of signal: added noise | `[operator report]` (HT §5.2) |

These fall on some tones of a word and miss others. A layout shares them
well only if every word has many tones in the span of the loss. **At
least two of them are regular**, the gate and the fast tumble, and a
regular layout
can coincide with a regular loss ([note 85][n85]). No source gives a
stable period to design against (SP §9).

### 2.3 Between a stripe and a few words: ten seconds to a few minutes

| Cause | Length of one loss | Time between | Depth | Evidence |
|---|---|---|---|---|
| RS-44 fades | 10 to 20 s, perhaps a minute `[operator report]`; at least 20 to 60 s on one pass `[measured]` | Not established | About 20 dB `[operator report]`; at least 14.6 and 21.2 dB below the best word `[measured]` | One 143 s record and two accounts (SP §3.4, §8) |
| The dip of 26 December | About 61 s, at two receivers 2,975 km apart | One event | At the better receiver, at least 4 to 5.5 dB below the level just before it and at least 10 to 11 dB below the peak of the record. The medians count only the slots where a tone was found (32 of 48), so the depth is a lower bound | *Derived here* from `[measured]` block medians; cause not known (MEAS §2.1, §2.3, §6) |
| Slow tumble, small satellites at 437 MHz | Perhaps 10 to 45 s, taking half the measured period as one loss; 5 to 23 s by the review's other reading. Neither was measured directly | 20 s to 1.5 min | Swings of 5 to 10 dB at periods of 1 to 1.5 min and 1 to 3 dB at 20 and 30 s; lower bounds | Periods and swings `[measured]`, ten passes, one site; null lengths `[derived]`, assuming one null per fluctuation, which the sources do not establish (SP §3.1, §3.3, §8) |
| Blocked event, walking in a city | 47 to 70 s mean at 20° elevation; 1 in 100 exceeds 4.5 to 6.7 min | Clear events of 14 to 36 s mean | 13 to 20 dB behind buildings | `[standard]`: a lognormal fitted to helicopter measurements at 2.2 GHz in one city region, for 20° and above. Statistics and times `[derived]`. Not for a standing terminal, and short breaks are absorbed into the surrounding state (BS §4.4, §11.1, §11.3) |
| Blocked event, walking in a suburb | 18 s mean at 30° and 1.0 m/s; 1 in 100 exceeds 73 s | — | About 10 dB behind trees | As above |
| A tree crown | 5 to 8 s walking; 50 to 570 s for a standing terminal under a pass, from an assumed sweep rate that was not verified | Gaps of 20 to 30 s walking | 10.6 to 19.9 dB at 870 MHz; 5 to 14 dB scaled to 435 MHz; 1 to 8 dB scaled to 145 MHz | Depths `[measured]` at 870 MHz; scaling `[derived]` outside its tested range; times `[review inference]` (VW §7.4, §9) |
| Skyline ramp as a satellite rises | 33 to 105 s at 145 MHz and 19 to 61 s at 435 MHz from 20 dB down to 1 dB | Once at each end | 6 dB at the geometric skyline | `[derived]` from knife-edge theory (BS §8.3) |
| Ground-reflection lobes | 2 to 43 s more than 10 dB down | 23 to 421 s at 10° | 6 to 20 dB | `[derived]` (SP §5.1) |
| Faraday nulls on linear antennas, 145 MHz | 5 to 104 s below −10 dB | 25 to 506 s; regular over a few cycles | 20 % of time more than 10 dB down | `[derived]` (SP §8) |
| Auroral or equatorial patch | 38 to 400 s; whole pass at worst | Once per pass | Rayleigh at worst | Structure `[measured]`; durations `[derived]` (SP §6) |
| Quiet HF path, 0.01 to 0.1 Hz spread | 2 to 19 s average at −10 dB; 1 in 100 four times longer | Random | Rayleigh | `[derived]` from the model (HT §12.1) |
| Two-ray nulls on HF | 2 s to 5 min | Beat periods of 17 to 2,000 s in this range (6 to 2,000 s over all); regular | For equal rays 14 % of each period is below −10 dB, and 9.7 % at a ratio of 3 dB. At the 6 dB ratio measured the null is 7 dB deep | `[derived]`; periods from shifts measured on one path in 1967. The ITU handbook gives such fades as a fraction of a second to a few seconds (HT §2.4, §16) |
| Slow swings on a good HF link | About 10 s | — | 10 to 20 dB | `[measured]`, vendor logs, three links (HT §3.1) |

**Blocked durations depend on how a blocked state is defined.** The two
rows above are from the newer ITU model, which clusters a slow signal
level and sets minimum event lengths. The model it replaced set
thresholds on a local mean at 1.5 GHz in suburban and wooded places. Its
blocked events are about ten times shorter: medians of 1.5 to 3.3 m, and
mean episodes that are not clear of 7 to 12 s for a walker. "A state
duration is a property of the classification rule as much as of the
surroundings" (BS §4.5, §15 item 3).

**This is the range in which the fades of 24 December and the dip of
26 December fell**, and the range in which the layout decides the
outcome. The 73 s loss of 26 December is in the next table. A loss of 20 to 60 s takes one
to three whole 20.48 s words when the words are sent one after another.
It takes about a seventh to four tenths of every word when seven such
words are striped together.

### 2.4 Several words to most of a message: minutes to tens of minutes

| Cause | Length of one loss | Depth | Evidence |
|---|---|---|---|
| Terrain or a skyline mask at the start or end of a pass | On an overhead pass 70 to 88 s to clear 5°, 125 to 164 s to clear 10° and 198 to 285 s to clear 20°. On a pass that peaks at 12°, up to 139 s and 307 s for 5° and 10° | Complete below the mask | `[derived]` from orbit geometry (SP §2.3) |
| A house or a hill between a standing terminal and a passing satellite | House 16 m wide at 15 m: about 3 to 19 min. Hill 2 km wide at 5 km: about 75 s to 7.5 min. Orders of magnitude (section 3.2) | Blocked | `[derived]`, geometry (BS §7.4; [note 20 §4.4][n20]) |
| Going indoors, or coming out | The level steps in about 1 to 5 s, then stays for as long as the terminal is indoors | Houses 5 to 10 dB median; large buildings 22 to 47 dB; deep interiors 53 to 73 dB. The values from 27 dB up are levels below a line-of-sight reference, not entry loss, and are lower bounds | House medians `[measured]` at 88 to 756 MHz; the 22 dB figure is second-hand and read from a plot; the time course is `[review inference]` (BE §6, §11, §14 item 12) |
| A change of carrying position or heading | As long as the posture holds | About 10 dB at head level and 19 dB at the waist near 150 MHz | `[standard]`, read from a plot (BE §8, §11.2) |
| Reflections and obstructions at fixed directions around a station | About 1 to 6 min, once or twice a pass | Up to about 10 dB | `[review inference]` from ranges measured at one site at 437 MHz (SP §3.1, §8) |
| Rotation of a slow satellite (AO-7, about 20 min a turn) | 123 s below −10 dB, in nulls 600 s apart | 10 dB and more | `[derived]` (SP §3.3) |
| Receiver hears nothing at low elevation | 73 s recorded, at 9° to 15° | Tone found in 1 of 57 slots | `[measured]`, one pass; cause not known (MEAS §2.2) |
| LF and MF night fades | 3 min mean; 1 in 100 exceeds 8 to 10 min; 1.5 to 2.6 an hour | Below the lower decile | `[standard]`, two years of records (HT §6.1) |
| Focusing by travelling disturbances, HF | Minutes to tens of minutes, every 15 to 60 min | 20 to 30 dB second-hand | `[documentation]` (HT §3.3) |
| A poor HF link | Variation over 1 to 10 min | Not fitted by the usual model | `[measured]`, one link (HT §3.1) |
| Faraday null, Earth-Moon-Earth at 144 MHz | About 10 min in every 50 | Deep on linear antennas | `[derived]` from one evening (HT §7.1) |

### 2.5 Longer than the message, or everything after some moment

| Cause | Length | Evidence |
|---|---|---|
| The satellite sets, or the rest of the pass is behind a mask | The rest of the pass | `[derived]` (SP §2) |
| A transponder that stops: eclipse, low voltage, a mode switch | The rest of the pass; up to 35 min of eclipse | `[documentation]`, `[operator report]` (SP §3.6) |
| A terminal that stays in a shadow or a null | Unbounded | `[standard]`, `[review inference]` (BS §5.3; VW §10) |
| A terminal that stays indoors | As long as it stays | (BE §12) |
| Short-wave fadeout | 13 to 39 min mean by flare class; 90th percentiles 30 to 123 min. Measured events at two thresholds averaged 68 and 132 min | `[modelled]`; the last two `[measured]` (HT §4.1, §16 item 14) |
| Polar cap absorption, storm depression | Hours to days | `[documentation]` (HT §4) |
| Loss of the reflecting layer at dusk | Until dawn; one 7 MHz link fell 45 to 50 dB and was still 20 dB above the noise at that site | `[measured]`, one link (HT §4.5) |
| A shared, scheduled system (Swarm, 137 and 148 MHz) | 86 % of one-minute windows without delivery. The terminal sends only after a beacon and holds off above a noise threshold, so this is not a share of propagation time and cannot be divided among causes | `[measured]`, system level (SP §4.1, §12) |
| Meteor scatter at 100 mW | About two usable trails an hour | `[derived]` (HT §7.3) |

### 2.6 Losses that are not interruptions in time

These were met on the air or in the reviews. No arrangement in time
answers them, and they are listed so that they are not mistaken for
fades.

| Loss | What happened | Evidence |
|---|---|---|
| The listener started late | Both useful recordings of 26 December began 48.7 s into the first word. 39 of its 96 tones were never recorded | `[measured]` (MEAS §1) |
| The receiver searched the wrong frequency | No site decoded with the stock search. The signal lay about 406 Hz and 1,615 Hz from the predicted centre | `[measured]` (RC §4.1) |
| A receiver's audio filter | 11 % of the tones lay above one receiver's passband edge, the same share of every word | `[measured]` (MEAS §2.4) |
| The receiver changed band | During the quiet interval that ends the message | `[measured]` (RC §4.1) |
| Other signals in the passband | A control track that should find nothing found a line in 6 % to 20 % of slots at one site, and in none at the other two | `[measured]` (MEAS §2.5) |
| Noise that changes with the surroundings | Indoors 1 to 3 dB lower than outdoors in three of four measured cases, and 10 dB higher at 425 MHz in a city; 20 to more than 40 dB higher in limited, mostly industrial data | `[measured]` (BE §10, §11.2, §17.7) |
| A quiet channel that is quiet only on average | A 3 kHz channel at 2 to 9 MHz was free 0.34 to 0.92 of the time by hour at one site in one month, where free means clear for two minutes | `[measured]`, grey literature (HT §5.1) |

The late start is the exception: it is a loss in time as far as the
message is concerned. By tone count it removed 2.26 dB of the first word
and nothing of the others ([CALC §2][calc] Table D;
[note 90 §4.1][n90]). The first word's measured
energy at the better receiver was 6.2 dB below the second's, because the
part that was recorded was also weaker (MEAS §2.6).

## 3. The operator's situations, from moderate to worst

The tables of sections 3.1 to 3.3 grade by the convention of section 1.
The grade depends on the message as well as the path, so each row states
the case. Sections 3.4 to 3.6 say what they order by.

### 3.1 Walking outdoors from indoors, or the reverse

**The indoor part of a message is a change of level of unknown length,
not a fade.** It can cover the beginning, the end or all of a message
(BE §12).

| Grade | Case | What is lost |
|---|---|---|
| Moderate | Half of the message sent or received inside a house of ordinary construction | The indoor half is 5 to 10 dB down at the median. The message keeps 55 to 66 % of its energy, a loss of 1.8 to 2.6 dB. *Derived here* |
| Severe | The whole message inside such a house; or three quarters of it inside a large building | 5 to 10 dB throughout, with a spread of 3 to 6 dB: 9 to 15 % of positions exceed 13 dB, 34 to 40 % exceed 10 dB and 86 to 98 % exceed 3 dB `[derived]`. Or the indoor part is lost outright (22 to 47 dB median on main floors) and the message keeps a quarter, 6 dB |
| Worst | The whole message inside a large building, a basement or a garage | 22 to 47 dB median; 53 to 73 dB in deep interiors, limited by the measuring receiver. Everything is lost |

The depths keep the review's labels. House medians are `[measured]` at
88 to 756 MHz. The 22 dB median for main floors near 150 MHz is
second-hand and read from a plot. The values of 27 to 73 dB in large
buildings, at 150 to 162 and 439 to 500 MHz, are levels below a
line-of-sight reference, not entry loss, and are lower bounds. All are
from terrestrial sources. The shares of positions assume a normal
distribution in decibels (BE §11.1, §11.3, §12, §14 item 12, §17.5).

- **No record of level against time for a person walking through a
  doorway was found.** The step of about 1 to 5 s and the ramp of 0.5 to
  6 dB per second further in, on foot, are assembled from measurements
  in space (BE §6).
- The standard model for building entry fits neither the houses nor the
  large buildings measured (BE §17.1).
- The searches run found no measurement for a satellite source at 145 or
  435 MHz. One ITU report on the subject was not opened (BE §4.5, §16).
- Indoors the noise may rise as well, which costs margin without any
  loss of signal. In three of four measured cases it was 1 to 3 dB
  lower than outdoors, and in the fourth 10 dB higher (BE §10, §17.7).

### 3.2 A satellite climbing over obstructing terrain

**The loss is one contiguous block at the start of the pass, a quarter
to a half of it for a 10° skyline, ending in a ramp of tens of seconds
to minutes.**

| Grade | Case | What is lost |
|---|---|---|
| Moderate | A message spread over an overhead pass, with a skyline of 5° to 10° | 70 to 88 s at each end below 5°, or 125 to 164 s below 10°. A 10° mask takes 26 to 36 % of an overhead pass by one count (SP §2) and 25 to 38 % by another (BS §8.2): 1.2 to 2.1 dB. A 5° mask takes 13 to 22 % |
| Moderate to severe | The same over all time in view; or a mask of 15° to 20° on an overhead pass | A 10° mask takes 45 to 59 % of all time in view by one count and 42 to 62 % by the other: 2.4 to 4.2 dB, on both sides of the 3 dB line. On an overhead pass a 15° mask takes 34 to 51 % and a 20° mask 43 to 60 % (BS §8.2). It takes 198 to 285 s to clear 20° on an overhead pass and up to 351 s on a pass that peaks at 30° |
| Worst | A message sent mostly before the satellite clears the skyline; or a house or hill that crosses the path of a standing terminal | Everything sent while hidden. A house hides the satellite for about 3 to 19 min and a hill for about 75 s to 7.5 min, against a pass of at most 23 min from horizon to horizon. These are orders of magnitude: the review divides the obstacle's width by elevation rates of 0.3° and 0.05° per second, and does not give the rate at which the path sweeps sideways ([note 20 §4.4][n20]). At the slower rate it also lists, the satellite stays hidden for the rest of the pass |

- Durations are `[derived]` from orbit geometry. The two counts use
  different ranges of orbit height.
- Measured skylines were found only for flat Texas sites (mean 5° to 7°,
  90th percentile 11° to 17°) and two city centres (mean 26° to 28°).
  At the Texas means the mask takes 13 to 22 % of an overhead pass, not
  a quarter to a half. No
  statistics were found for hilly, mountainous or forested terrain
  (BS §8.1).
- The ramp at the skyline, from 20 dB down to 1 dB in 33 to 105 s at
  145 MHz, is theory for a single sharp ridge (BS §8.3).
- Most passes are low passes, and a low-orbit satellite spends 67 to 84 %
  of its time in view below 20° (BS §15; SP §2.2).
- On 26 December one receiver found nothing for the first 73 s it
  recorded, with the satellite at 9° to 15°. The cause is not known
  (MEAS §2.2).

### 3.3 A satellite that tumbles or rotates

**By energy, the rotation losses on record are moderate or on the edge
of severe. They were total for single words because one null lasted as
long as a word.** Evidence exists for periods from one second to about
twenty minutes, and for the relay in use no measured period was found.

| Grade | Case | What is lost |
|---|---|---|
| Moderate | Fast tumble, 1 to 2.5 s period, on linear antennas | Mean power −3 dB. 20 % of time more than 10 dB down, in pieces of 0.2 to 0.5 s. A word of tens of seconds shares it. A 5 s word holds only two to five nulls |
| On the line between moderate and severe by energy; total for the words it covered | Slow tumble, 20 s to 1.5 min period. RS-44 as recorded on 24 December | Nulls of perhaps 10 to 45 s `[derived]`, each as long as a short word. On 24 December four of seven 20.48 s intervals were more than 6 dB down, two of them by at least 14.6 and 21.2 dB. The mean level over the message was 4.3 dB below the best word (SP §3.4) and 3.0 dB below the mean of the three strong words (*derived here*). No clear-path level exists for that pass |
| Severe | A rotating relay on a low pass, with an antenna that favours the zenith | 52 to 74 % of the pass without usable signal (section 4): 3.2 to 5.9 dB |
| Worst | A null that outlasts the message | Not bounded. No distribution of fade length exists for RS-44 |

- The slow-tumble figures are `[measured]` on ten passes of four small
  satellites at one site, with a circular tracking antenna, and are lower
  bounds on depth (SP §3.1).
- For RS-44 the sources are two operator accounts, two recorded passes
  and one table of other stations' signal reports. Whether its fades are
  periodic is not established (SP §10).
- In that table, of 23 December, one station fell by about 10 dB for
  30 s or more, twice in three minutes, while another through the same
  transponder did not `[measured]`. The repository review reads that as
  a loss on the first station's own path `[review inference]`
  (RC §4.2). It bears on how the common dip of 26 December is read.
- AO-7 turns in about 20 minutes. Its nulls come 600 s apart, with 123 s
  of each below −10 dB `[derived]` (SP §3.2, §3.3).
- The dip of 26 December appeared at two receivers 2,975 km apart at the
  same time. That is consistent with a cause on the uplink or at the
  satellite, and one event does not exclude coincidence (MEAS §2.3).
- The better receiver of 26 December showed no deep fading at the scale
  of 1.28 s. Its level moved by 11 dB over minutes (MEAS §2.1).

### 3.4 Wind, vegetation and the atmosphere

**Wind moving vegetation gives fast, shallow fading in the one
measurement near the modem's frequencies, and near-Rayleigh fading in a
storm.** The depth at 145 MHz cannot be bounded from the evidence
(VW §10).

| Grade | Case | What is lost |
|---|---|---|
| Moderate | Light wind, leafy suburb, 220 MHz | 0.4 to 2 dB at 1 % of time, at 1 to 2 Hz. Averaged by any word |
| Severe | Heavy rain with strong wind inside a plantation, 240 MHz | Near Rayleigh: 10 dB fades 8.8 % of the time, 20 dB fades 0.9 % |
| Worst | Not measured. The Rayleigh distribution is the only bound available | — |

- These three rows are ordered by depth of fading, not by the convention
  of section 1. The vegetation review puts the storm under its worst
  case (VW §9).
- By energy the fading alone is moderate for a word of seconds, which
  averages fades that come once or twice a second.
- By energy the storm is severe. It lowered the mean received power by
  8 dB over 400 m of palms at 240 MHz, or by 17.5 dB on the paper's own
  figure per kilometre, which the paper does not reconcile with the
  8 dB (VW §6, §14 item 13).
- A third of six-minute records at 220 MHz changed character within the
  record. A steady state cannot be assumed over minutes (VW §5.7).
- Rain and season move the median by 1 to 8 dB at 462 MHz, over minutes
  to months (VW §6).
- Clear-air turbulence at 400 MHz was at the noise floor above 30°
  elevation and 0.2 dB at 2° to 4.5° (VW §8).

### 3.5 Walking through a forested area

**Three losses act at once, on three time scales**: a steady loss from
the depth of forest, a slow change as crowns and gaps pass, and fast
fading from walking through the interference pattern (VW §10).

| Grade | Case | What is lost |
|---|---|---|
| Moderate | The whole message from 10 to 50 m inside woodland | 0.6 to 2.5 dB at 145 MHz and 1 to 5 dB at 435 MHz, steady `[modelled]` |
| Severe | The whole message from 200 m inside; crowns crossing the path | 7 dB at 145 MHz and 13 dB at 435 MHz, plus 5 to 8 s per crown walking |
| Worst | A long forest path at 435 MHz; a terminal standing in a null | Ceilings of about 11 dB at 145 MHz and 18 dB at 435 MHz on a horizontal path, with Rayleigh fading on top. A terminal that stops in a null stays in it |

- Fast fades last 0.2 to 0.6 s at 145 MHz and 0.07 to 0.2 s at 435 MHz
  for a walker `[derived]`.
- The rows are ordered by depth of forest. The 11 dB ceiling at 145 MHz
  is inside a 13 dB margin; that row is worst for the terminal that
  stands in a null, which no margin bounds.
- Tree-shadow lengths were measured at 1.5 GHz from a vehicle. Their
  scaling to 145 and 435 MHz is untested (VW §7.3).
- For an elevated path the published frequency laws, extrapolated below
  their range, disagree by a factor of 1.5 at 435 MHz and 5 at 145 MHz
  (BS §9.3).

### 3.6 Losses the operator did not name

This table does not follow the convention of section 1. The sources give
no message to grade against, so each row runs from the lightest case
found to the heaviest, by length and depth. Figures, conditions and
labels are in section 2.

| Situation | Lightest found | Heavier | Heaviest |
|---|---|---|---|
| A relay that is gated or shared | Stronger users would lower the relay's gain for the length of their transmissions, 5 to 13 s. This is a mechanism; it was not measured on a transponder (SP §3.6) | The TO-108 gate: 71 % of time lost, in 5 s pieces | The relay stops for the rest of the pass |
| A walker in a city, satellite path, from a model at 2.2 GHz for 20° and above | Suburb: blocked 18 s at a time on average | City at 20°: blocked 47 to 70 s at a time; 40 to 75 % of distance blocked | One blocked event in a hundred lasts 4.5 to 6.7 min; no longest event is bounded |
| HF sky wave | Disturbed path with 1 Hz of Doppler spread or more: fades of tens of milliseconds. Under the fading model a word of about 8 s or longer stays within 3 dB of the mean in 99 % of cases | Quiet path: fades of 2 to 19 s, a whole short word. 1 % of 5 to 20 s words are 6 to 20 dB down | Fadeout, storm or dusk: the path closes for tens of minutes to days |
| LF and below | Night fades of 3 min against words of hours: averaged. So is the hour-long minimum at sunrise or sunset (HT §6.5, §12.1) | Night fades against 20 s or 123 s words: several words lost | Below 9 kHz a tone lasts thousands of seconds, so an hour's loss is about one tone, and a large part of a word of few tones ([note 50 §12][n50]) |
| The receiver's own side | A filter removes a fixed share of tones: 11 % on 26 December, 0.5 dB | A late start takes the beginning: 39 of the first word's 96 tones on 26 December | Wrong frequency: nothing decoded |

## 4. Compound cases

The causes are not exclusive, and no source establishes that they are
independent. The satellite review assembles six cases (SP §7), all
`[review inference]`. Three are given here.

- **A rotating satellite on a low pass with an antenna that favours the
  zenith.** A pass that peaks at 20° is above 10° for 60 % of its 18.1
  minutes. If rotation then leaves the signal within 10 dB of its peak
  for 80 % of the time, about 48 % of the pass carries signal. At the
  rate of the one RS-44 recording it is about 26 %, or 4.6 minutes in
  pieces of tens of seconds. (The review prints 4.7; 10.8 minutes times
  three sevenths is 4.6.)
- **A gated relay on an overhead pass**: 2.1 to 3.0 minutes of signal in
  2 s pieces.
- **A relay that stops**: nothing sent later in the pass arrives.

Two more follow from the notes above. *Derived here.*

- **A walker who leaves a building during a pass, under a rotating
  relay.** The indoor part is lost or weakened by 5 to 47 dB; the outdoor
  part carries the relay's fades and, among trees or buildings, blocked
  events of tens of seconds.
- **A late listener at low elevation.** On 26 December one site lost the
  first 48.7 s to its own start and found nothing in the next 73 s.

## 5. What these losses do to a message

### 5.1 Share of a message removed by one loss

The share is the length of the loss over the airtime. The margin shown
is what would cover it if every word shared the loss evenly:
`10 log10(1 / (1 − share))`. *Derived here.*

| Loss | 143 s message | 492 s message | 1,024 s message | 2,662 s message |
|---|---|---|---|---|
| 10 s | 7 %, 0.3 dB | 2 %, 0.1 dB | 1 %, 0.0 dB | 0.4 %, 0.0 dB |
| 20 s | 14 %, 0.7 dB | 4 %, 0.2 dB | 2 %, 0.1 dB | 0.8 %, 0.0 dB |
| 60 s | 42 %, 2.4 dB | 12 %, 0.6 dB | 6 %, 0.3 dB | 2 %, 0.1 dB |
| 3 min | all | 37 %, 2.0 dB | 18 %, 0.8 dB | 7 %, 0.3 dB |
| 10 min | all | all | 59 %, 3.8 dB | 23 %, 1.1 dB |

The four airtimes are the message of 24 December (seven words of
20.48 s), the message of 26 December (four words of 122.88 s), the
longest group the present rule allows, and 130 words of 20.48 s.

**Shared evenly, most single losses of section 2.3 cost a message less
than 3 dB.** Taken whole by one or two words, the same losses cost those
words everything. That is the difference between the two on-air failures
and what the same energy could have delivered ([note 10 §8][n10]).

### 5.2 Share of time removed by a recurring or persistent loss

*Derived here* from the shares in section 2.

| Cause | Share lost, as the source gives it | Margin that covers it if shared evenly |
|---|---|---|
| Fast tumble or Faraday rotation on linear antennas | Mean power −3 dB | 3.0 dB |
| 10° mask on an overhead pass | 26 to 36 % | 1.3 to 1.9 dB |
| 10° mask over all time in view | 45 to 59 % | 2.6 to 3.9 dB |
| RS-44, 24 December record | Mean level 3.0 dB below the three strong words; no clear-path reference | About 3 dB |
| A city street at 20° to 30°, model at 2.2 GHz | 40 to 75 % of distance | 2.2 to 6.0 dB |
| TO-108 gate | 71 % of time | 5.4 dB |

The 86 % of minutes without delivery in the Swarm system (section 2.5)
would be 8.5 dB, but it is a system figure and not a share of
propagation time.

**The shares that occur are within reach of margins in use**: 3 to 9 dB
(SP §9). A 13 dB margin is spent partly on absence before any is left
for noise. The guidelines of one broadcast system take another view for
a walker: continuity comes from margin and the user's cooperation, and a
long interleaver can make reception worse below about 4 dB of margin
(BS §5.3, §15 item 14). [Note 90 §5.2][n90] takes this up.

### 5.3 What the losses have in common

All points are `[review inference]` from the reviews named.

1. **Losses are concentrated.** Apart from the fastest fades, every cause
   removes one or a few contiguous stretches of seconds to minutes
   (SP §9; BS §11.2).
2. **Lengths have heavy tails.** Fitted blocked durations are lognormal,
   with no upper limit. Fitted clear intervals follow power laws with no
   finite mean. Models with
   exponential tails make long blockages look impossible, and the longest
   events have causes outside the models (BS §10). The calculations of
   this pass use exponential durations ([CALC §3][calc]) and so
   understate long losses.
3. **Onsets are unrelated to the message.** Nothing found suggests that
   losses favour the beginning, the middle or the end (HT §12.3). On a
   satellite pass the beginning and the end are the most exposed, to
   masks, low elevation and a late listener.
4. **Depth is often two-valued.** Clear, or 13 to 20 dB down behind a
   building at the frequencies measured. Between about 5 and 13 dB a
   further decibel of margin buys little availability in a city
   (BS §6.3). At 145 and 435 MHz the blocked level is expected to be
   shallower, and that is unmeasured (BS §9).
5. **The same event is moderate in one place and total in another**, and
   the operator cannot know which beforehand (BE §12).
6. **Slow paths are the hard case for short words.** A quiet HF path, a
   standing terminal and a slowly rotating relay all give losses as long
   as a word (HT §12.3; BS §11.2).
7. **Several regular losses exist**: gates, tumbles, two-ray and Faraday
   nulls, ground lobes, radars. They argue against regular placement
   (HT §12.3; SP §9).
8. **A steady state cannot be assumed over minutes** (VW §10).
9. **Noise rises are losses too**, and an equal-weight sum is exposed to
   them: one burst can outweigh a whole span unless it is bounded
   (HT §5.3, §12.3).

### 5.4 What no arrangement of the message covers

- **A loss that takes more than the margin's share of the whole
  message.** The limit set by the message's own energy applies to every
  layout and every code ([note 70][n70]).
- **Everything after a moment, when that is more than the margin's
  share**: a relay that stops, a satellite that sets, a band that
  closes, a terminal carried into a concrete building and left there.
  Only what was already sent counts. In energy terms a message spread
  evenly survives the loss of its last part up to the margin's share,
  like any other loss. Beyond that share it leaves nothing decodable,
  where words sent one after another would have delivered those already
  complete ([IC §16][ic] item 4). The satellite review reads this as favouring
  arrangements in which an early part of a transmission is useful by
  itself (SP §9 item 5). [Note 90 §5.2][n90] sets out the trade.
- **A path that changes slowly against the message.** The share lost is
  then all or nothing by chance ([CALC §3][calc]). Only a longer message,
  a repeat or another time changes it.

The reviews' remedies for these are a different time, frequency or
route, or a message long enough to outlast the loss (HT §12.1).

## 6. How good the evidence is

| Subject | What exists | What was not found |
|---|---|---|
| RS-44 fades | Two operator accounts; a 143 s level series of 24 December; the two-receiver record of 26 December; a table of other stations' signal reports of 23 December | Period, depth distribution, duration distribution, share of a pass, uplink and downlink separately (SP §10) |
| Blockage for a walker or a standing terminal | Vehicle and helicopter measurements at 860 MHz and above, converted | Any measurement at 145 or 435 MHz; any measured blockage duration on foot or standing still (BS §12) |
| Skylines | Flat sites in Texas and two city centres | Hilly, mountainous or forested terrain (BS §8.1) |
| Building entry | Houses at 88 to 756 MHz; large buildings near 150 and 450 MHz | Level against time through a doorway; a satellite source at 145 or 435 MHz; the main compilation report, which was not opened (BE §16) |
| Vegetation and wind | One suburb at 220 MHz in light wind; one plantation at 240 MHz in a storm | Wind fading at 145 MHz; strong wind in the suburb; fade lengths on foot (VW §11) |
| HF fade lengths | The Rayleigh model, checked by simulation | A measured distribution of fade durations for any sky-wave path (HT §13) |
| Channel occupancy and noise | One site and month at HF; one lightning example | Busy and idle durations for narrow channels; indoor noise at 145 MHz (HT §13; BE §14) |
| The modem's own signal through a fade | Per-word energies from two recordings | Energy at each tone's own position; any pass sent with the present layout (MEAS §7; RC §4) |

**The largest gap is the first row.** No measured fade statistics were
found for the relay on which the failures occurred. The archive of
SatNOGS observations and the amateur mailing-list threads were not
searched (SP §13, §14). A calibrated record of its
beacon over several whole passes at more than one site, with a station's
own carrier through the transponder, would supply most of them (SP §10).

## 7. What this note does not establish

- **How often any situation occurs.** The grades are by effect, not by
  probability. Few of the sources give a rate of occurrence.
- **Any duration at 145 or 435 MHz as measured**, except the two RS-44
  recordings and the satellite measurements at 437 MHz.
- **That the causes are independent**, which the compound cases assume.
- **That an even share of a loss is delivered by any layout.** Section 5
  uses the energy rule, with its conditions ([note 10 §3][n10]).
- **What the modem does on the air in any of these situations.** No
  transmission has used the present layout. Synthetic tests of the
  present receiver do exist: blackouts of 20 s to 105 % of a word, deep
  fades, the TO-108 gate and the fitted series of 24 December
  ([RC §4.3][rc]). Most give the receiver a known opening, and the
  repository says of the gate series that they are "not delivery odds".
  No noisy result exists for a long loss that leaves fewer than all of a
  word's labels ([RC §5.9][rc]).

Each topic note carries the full list of what its review could not
obtain.

## 8. Open questions

1. What are the period, depth and duration statistics of RS-44 fades, and
   are they the same at two sites?
2. How long is a blocked event for a person on foot at 145 and 435 MHz?
3. What does the level do, second by second, as a terminal is carried
   through a doorway?
4. How deep is wind fading at 145 MHz in strong wind?
5. How long do fades last on the HF paths in use?
6. Which of the regular losses have periods stable enough to coincide
   with a layout?
7. What share of real messages would have met each grade? That needs the
   answers above and a record of the modem's own use.

[n10]: 10-the-requirement-and-the-present-structure.md
[n20]: 20-terrain-buildings-and-the-body.md
[n30]: 30-vegetation-wind-and-walking.md
[n40]: 40-satellite-paths.md
[n50]: 50-hf-lf-and-terrestrial-paths.md
[n70]: 70-what-theory-supports.md
[n85]: 85-interleaver-constructions-and-receiver-cost.md
[n90]: 90-possible-implementations.md
[ic]: reviews/review-interleaver-constructions-and-receiver-computation.md
[bs]: reviews/review-blockage-shadowing-state-statistics.md
[be]: reviews/review-building-entry-body-and-pedestrian-transitions.md
[vw]: reviews/review-vegetation-wind-and-forest-paths.md
[sp]: reviews/review-satellite-path-interruption-time-structure.md
[ht]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md
[rc]: reviews/review-repository-interleaving-and-field-evidence.md
[calc]: calc/README.md
[meas]: measurements/rs44-20261226-fade-record/README.md

# Interleaver constructions and what each costs a receiver

26 December 2026 · topic note of the interleaving research pass · synthesis of evidence reviews and calculations, with no new web research · research only: no modem code, interface or planner value is changed

Built from the [constructions review][ic] (IC) in full with its [script output][ic-out]; sections 2 and 7 of the [repository review][rc] (RC; branch `main`, commit `9896a34f`) with its [script output][rc-out]; and the [calculations][calc] (CALC) with their outputs. The question and the modem facts are in the [research brief][brief], as corrected by the [synthesis brief][synth]. This note describes and compares constructions. It chooses none.

The user's concern, in their words: "I am very concerned that the interleaving structure chosen is not adequate to maximize tolerance for interruption and maximize computational ceiling." This note treats the two objectives as equal.

**No construction read here delivers both objectives at once. A loss that covers a large share of a message is tolerated only when every word's symbols lie evenly along the whole message, and every layout that does this depends on the number of words. A receiver with no header must then be able to form 130 layouts for a message of at most 130 words, or 8,515 if it may have joined late by whole words, unless it observes both ends of the message** `[derived]`. For a text message, which is at most 84 words, the counts are 84 and 3,570 (section 7.2). A stream (convolutional) layout needs no length and has one layout, but it protects only against losses shorter than its fixed span, and stretching the span to the message costs nearly double the airtime or about 3 dB of energy `[derived]`. The present structure, stripes inside groups of at most seven words, spreads evenly inside one group and not at all beyond it `[derived]`.

The property called "spread" in the turbo-code literature is not the one that matters. It is bounded by `√(2N)` slots, 1.1 % of the airtime of 130 words of 128 symbols `[proven, second-hand; derived]`. What governs a long interruption is how evenly each word's own symbols are placed. **Every regular layout tested loses a whole word at certain periods of an on-off loss while the message keeps half its energy. Layouts with a pseudo-random order lost none in about 12,000 sampled patterns per case, but they pay a statistical price that grows with the margin and falls with the number of tones per word.** For a uniformly random layout of the whole message, with 128-symbol words and 130 words at a 1 % risk, the price is 1.7 dB at half lost and 8.1 dB at nine tenths lost, under any loss pattern fixed without knowledge of the layout, one contiguous loss included `[derived]` ([IC §6.4][ic-64], script F). A layout with one symbol of each word per stripe pays at most about the same, and only under a loss scattered at the scale of single tones: IC's script bounds it by the binomial spread, which is within a few per cent of those figures, and CALC has no row for 128 tones. Under one contiguous loss that layout is within one or two symbols of perfect balance (section 3.4). The review and the calculations were made separately and agree to within one tone wherever they overlap.

**For a word of few long tones, striping itself costs margin under a repeated fade.** With 96 tones of 1.28 s, and under each of the four gates calculated for such tones, the worst word needs more margin when striped than when sent on its own: 0.2 to 1.8 dB more in the present groups and 0.2 to 1.1 dB more in a layout spread over the whole message. Between the two striped layouts the difference goes either way, from 0.8 dB against the whole-message layout to 0.7 dB in its favour. With 1,280 tones of 16 ms the three are within 0.2 dB of one another under the three gates calculated for those tones `[derived]` ([CALC §2][calc-2], Table E; section 4). Striping still wins against a loss as long as a word. The figures are tone counts at the worst phase, not decoding probabilities.

**The receiver already pays for the present seven widths** in layouts searched, clock trials, a raised admission cutoff, spectral history and listening time, **and no throughput measurement of the present multi-width receiver was found in the parts of the repository that RC read** `[code; documentation]`. With a longer span the spectral history grows in proportion and the layouts grow with the message length. The arithmetic after the tone energies is small for one layout at the sizes considered: about 17 million additions to rescore 130 words of four copies and 170 million with 40 copies. Trying all 130 lengths takes at most 2.2 × 10⁹ to 2.2 × 10¹⁰, as upper bounds that charge every length the full message. Decoding an outer code over 130 words takes under a million field operations `[derived]` (sections 7.3 and 7.4). These are counts of operations for a receiver that already has timing, frequency and clock rate. Nothing was timed.

Every shortfall figure in this note counts surviving symbols. None is a decoding probability.

## 1. How to read the figures

- **Labels** are the sources' own and cover the figures before them in a sentence, bullet or table cell. `[code]` is modem source as quoted by RC. `[documentation]` is prose: repository guides, a patent or a vendor page. `[standard]` is a published specification. `[proven]` and `[bound]` are mathematical results. `[derived]` is arithmetic from a stated model, reproduced by a script or program of this pass. `[modelled]` and `[simulated]` are outputs of a simplified model and of a source's simulation. `[review inference]` is a reviewer's reading and can be wrong. "Second-hand" means the reviewer read a citing source. "Tool summary" means the page reached the reviewer as a summary written by the fetching tool. *Derived here* marks arithmetic done in this note, with the working shown.
- **Citations** give the source and its section, as in ([IC §3.5][ic-35]). "Script A" to "script J" are sections of the [IC script output][ic-out]. Tables A to E are in the [layout output][calc-layout] of CALC. External sources are linked once.
- **Losses are stated as a share of the message**, with the margin that equals it: 3 dB is 49.9 %, 6 dB 74.9 %, 10 dB 90.0 % and 13 dB 95.0 % `[derived]` ([IC §1.2][ic-12]). This note does not grade losses as moderate, severe or worst. That grading belongs to the propagation notes.
- **Names of standards.** DVB-S and DVB-SH are satellite broadcasting standards of the Digital Video Broadcasting project, published by ETSI. CCSDS is the Consultative Committee for Space Data Systems.

| Term | Meaning in this note |
|---|---|
| Symbol, tone | One transmitted tone visit. The two words mean the same here |
| Word | The `n` symbols decoded together. In the modem `n = 32L`: 32 labels, each sent `L` times (copies) |
| Message | `W` words in `N = W·n` slots of airtime |
| Layout | The rule that says which symbol of which word occupies each slot. An interleaver is one way to state a layout |
| Block interleaver | A layout defined over a block of known length, here the message. The receiver must hold the block and know where it starts and ends |
| Stream (convolutional) interleaver | A layout made by passing symbols through delay lines of different lengths, visited in rotation. It has no block and no length |
| Span | The time from a word's first symbol to its last |
| Stripe | A run of consecutive slots holding exactly one symbol of each word striped together. IC calls it a round. The repository also says "round" for one repetition of a word's 32 labels; this note calls that a copy |
| Width, group, lane | RC's terms for the present structure: the number of adjacent words striped together; one such set of words; one word's place in its set |
| Balance | Every word has the same share of its symbols inside any stretch of the airtime |
| Discrepancy | For one word: the largest difference, over all contiguous intervals, between the symbols of that word inside the interval and the number an even spread would put there. Counted in symbols |
| Pairwise spread | Symbols close together in code order are at least `S` slots apart on the air |
| Gate | A loss that switches off and on with a fixed period |
| Layout hypothesis | One candidate layout the receiver must try because nothing tells it which the sender used. For a whole-message layout it is a (length, start) pair; in the present receiver it is one width |
| Fixed gather | Deinterleaving by table lookup, with no arithmetic on the data |
| Look, base look | The base look is a fixed interval of 128 samples, 16 ms, or of 256 samples, 32 ms, on the lattice with 31.25 Hz spacing. A tone lasts a whole number of base looks, its "looks": 1, 2, 4, 10, 20, 40, 80 or 160, and 5 in a denser list `[code]` ([RC §2.3][rc-23], [§7][rc-7]) |
| Hop, projection step | The step between two rows of the receiver's spectral history: a quarter of the base look for one look per tone, half for two to ten looks, and the whole base look above ten `[code]`. RC calls it the hop, the projection hop and the projection step ([RC §2.3][rc-23], [§7][rc-7]) |
| Search row, spectral history | The history is the receiver's stored spectrum, one row per hop: `rows = history / hop + 1`. A search row is one such row. The history budget is stated in search rows `[code]` ([RC §2.3][rc-23], [§2.8][rc-28]) |
| Tone position, bank | A row holds one power for each position a tone can take, and two statistics `[code]` ([RC §2.8][rc-28]). RC's script speaks of the 32-position and the 64-position bank, with rows of 136 and 264 bytes for each window ([RC script output][rc-out], section 5) |
| Frequency window | A row holds its powers and statistics once for each frequency window, and RC's examples have six. RC uses the term and does not define it. This note reads it as one of the frequency ranges the receiver searches ([RC §2.8][rc-28]) |
| Cursor | RC quotes the source: the receiver keeps "one cursor per possible layout, with one shared FFT history", where FFT is the fast Fourier transform and the history is the spectral history above. The guide calls it an onset cursor. RC does not define it further. This note reads it as the receiver's running position in one candidate layout ([RC §2.8][rc-28]) |
| Address bank, address cache | RC quotes the guide: each searched width has "a separate onset cursor and address cache", and the workspace budget charges `width + 1` code banks per address. RC does not define them. This note reads them as the stored codes against which a word's keyed address is scored ([RC §2.8][rc-28]) |
| Admission cutoff | The receiver raises it with the number of trials, `windows × search count`, against a baseline `[code]`. RC does not define it further. This note reads it as the threshold a candidate word must pass to be admitted ([RC §2.8][rc-28]) |
| Search count | The sum of the clock-slope trials over the widths from one to the profile's width `[code]` ([RC §7][rc-7]) |
| Satellite calendar | RC uses the term and does not define it. What RC gives: on satellite calendars the squared threshold rises for "the seven public profiles", each calendar must fit a work cap of 1.0, and at most seven are kept ([RC §2.8][rc-28], [§7][rc-7]) |
| Automatic | The setting named in one throughput measurement on a graphics processor. RC quotes it and does not define it ([RC §2.8][rc-28]) |

**Shortfall in decibels.** IC defines it for one loss pattern as `10·log10(mean surviving fraction over all words / surviving fraction of the worst word)`. Zero means the worst word lost exactly the message's share ([IC §1.2][ic-12]). CALC section 4 uses the same quantity: the worst word's tones against its fair share ([CALC §4.2][calc-42]). CALC section 2 reports the margin the worst word needs, `−10·log10` of its retained share, beside an "ideal" or "average" column; the difference is the shortfall. The definitions agree, with two differences of counting:

- IC counts a slot as lost when its centre lies in the loss, and measures against the loss actually realised. CALC counts every slot the loss touches as lost and, for gates, compares with the time average. A gate edge then costs whole tones that a single unbroken word pays as well, so part of a CALC gate figure is not a property of the layout (section 4).
- IC quotes the level exceeded with 99 % probability. CALC's summary quotes 99.9 %; its output holds both.

Both count symbols. Whether a word decodes with what it keeps is the subject of the coding and detection notes. CALC shows that for a detector adding tone energies with equal weight only the total energy that arrived matters, on six stated conditions ([CALC §1][calc-1], [§1.2][calc-12]). The sixth, added late in the pass, is that the surviving tones still tell the words apart. A rival word agrees with the true word in some labels, so when a loss leaves a handful of tones the count of tones understates the cost, and the loss can be total ([CALC §5][calc-5]; sections 5, 10 and 11).

## 2. Two properties are both called spread

**The spread measured for turbo-code interleavers cannot cover a long interruption. Balance can.**

- **Pairwise separation.** Ramsey ([MIT RLE Technical Report 478, 1970][src-ramsey], opened) defines an `(n2, n1)` interleaver as one whose output never has, in any `n2` consecutive symbols, two that were fewer than `n1` apart at the input. A burst of at most `n2` symbols then touches code symbols at least `n1` apart ([IC §2.1][ic-21]).
- **The turbo-code measure.** With spread defined as the smallest value over pairs of `|i − j| + |π(i) − π(j)|`, no interleaver exceeds `√(2N)` `[proven, second-hand]`. S-random designs typically reach about `√(N/2) + 1`, and the linear interleavers that reach the bound are too regular to be good turbo interleavers `[second-hand]`, all from [Takeshita's survey][src-takeshita-survey] (tool summary). [Xie, Wang and Li][src-xie] (opened) built S-random interleavers of length 128 with spread 7 or 8 ([IC §2.2][ic-22]).
- **Why it does not govern a long loss.** A spread of `S` says nothing about a burst longer than `S`. The bound is 64 slots for `N = 2,048` (3.1 % of the airtime), 182 for `N = 16,640` (1.1 %, or 1.4 word periods) and 577 for `N = 166,400` (0.35 %) `[derived]`. A loss of a quarter or a half of a message is one to two orders of magnitude longer `[review inference]` ([IC §2.3][ic-23]).
- **What does govern it.** If word `w` has discrepancy `D_w` symbols, a contiguous loss of a share `f` of the airtime removes at most `f·n + D_w` of its `n` symbols, and the shortfall is at most `−10·log10(1 − D_w / (n(1 − f)))` `[derived]` ([IC §2.3][ic-23]).
- **Where pairwise separation still matters:** keeping the copies of one symbol apart. For a known number of copies `L` in `N` slots, equal spacing `N/L` is best. If copies are added one at a time, the golden-ratio rule keeps the smallest separation at least 0.447 of `N/L` for every `L` (0.52 to 0.76 for 2 to 40 copies on 4,096 slots) and bit reversal keeps 0.50 to 1.00 for prefixes `[derived]` ([IC §5.4][ic-54]). The present coded word has no such guarantee: its `32L` slots are in one keyed shuffle `[code]` ([RC §2.2][rc-22]).

The S-random, dithered relative prime, permutation-polynomial and almost-regular families guarantee a pairwise spread and are defined per length ([IC §4.2][ic-42], [§4.3][ic-43]). They appear in the table of section 8 and are not treated further.

## 3. The constructions, family by family

Figures for one contiguous loss and for gates are IC's unless marked: 128 symbols per word; 16 and 32 words for gates and for losses of 25, 50 and 75 %; every length from 2 to 130 words for a loss of half the airtime (scripts E and G) `[derived]`. The table of section 4 holds the gate figures and the losses of 25, 50 and 75 % for every layout.

### 3.1 Word-serial order

**No guarantee: a loss as long as a word removes it.**

- **One contiguous loss.** Losses of 25, 50 and 75 % erase words. With 96 tones per word, a loss of 10 % of a four-word message costs the worst word 2.19 dB and 25 % leaves it nothing; a 13 dB margin covers a loss of 0.237 of a four-word message and 0.007 of a 128-word one `[derived]` (CALC Tables B and C).
- **Gates.** 34 to 39 % of sampled half-off gates erase a whole word. A gate fast against the word costs little beyond its own edges: 5.77 dB against a 5.44 dB average for 2 s on in 7 s and a 20.48 s word of 1,280 tones `[derived]` (CALC Table E).
- **Receiver.** One word of memory, no added delay, no length needed, one layout.
- **In the modem** this is every case of width one: a single-word message, frequency hopping, every waveform that is not coded MFSK (the repository's coded multi-tone waveform), and words longer than half the history budget `[code]` ([RC §2.6][rc-26], [§6][rc-6]). RC lists three more: a word of more than 140 copies below ten looks, or more than 100 from ten looks, which the cap on copies per group leaves at width one; the single trailing word of an odd count when the width is two; and a group that holds an explicit quiet transmit slot, which is sent unstriped `[code]` ([RC §2.4][rc-24], [§6][rc-6]). A build with an older rule differs again: the rule of 25 December sent 122.88 s words unstriped, and RC infers that the 26 December pass used that rule ([RC §6][rc-6], item 12; section 13, RC item 11).

### 3.2 Stripes within fixed groups: the present structure

**Even spreading inside one group of at most seven adjacent words, and none beyond it.**

- **Rule** `[code]`. Only fixed-frequency coded MFSK is striped. The width is the smallest of a lane cap of four to seven, a cap of 280 or 200 copies per group, and a history budget divided by the word length. The budget is 35,840 search rows times a hop of 4, 8 or 16 ms below ten looks per tone (143.36, 286.72 or 573.44 s), and the smaller of 128,000 rows times the hop and 1,024 s from ten looks ([RC §2.3][rc-23]). Groups are filled from the front and the last two are balanced: eight words become 4 + 4 and sixteen become 7 + 4 + 5 ([RC §2.4][rc-24]).
- **Placement.** Tone `i` of lane `λ` in a group of width `w` goes to slot `stripe × w + (λ + rotation(stripe)) mod w`, where the stripe number is `32⌊i/32⌋ + π(i mod 32)`, `π` is a fixed public permutation chosen by width and lane, and the rotation is a fixed 32-bit hash of the stripe number `[code]`. The map is one to one and every stripe holds exactly one tone of each lane `[derived]`. The source gives the purpose of the rotation as avoiding lock to a periodic relay gate, and of the lane permutations as acquisition. Nothing in the cross-word placement is keyed. A tone stays inside its own block of 32 stripes: 3.584 s for 16 ms tones at width seven, 163.84 s for 1.28 s tones at width four ([RC §2.5][rc-25]).
- **One contiguous loss** `[derived]`. A loss of duration `D` inside a group of `w` words of duration `T` removes close to `D/(wT)` of every word of the group, to within a tone or two, and nothing from other groups. A loss that covers a group removes all its words ([RC §2.7][rc-27]). Whole tones left to the worst word of 1,280 (40 copies of 16 ms tones) at the worst alignment, the repository's own check, reproduced by RC and by CALC Table A:

| Blackout | Width 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 5 s | 966 | 1,122 | 1,174 | 1,200 | 1,216 | 1,226 | 1,234 |
| 10 s | 654 | 966 | 1,070 | 1,122 | 1,154 | 1,174 | 1,189 |
| 20 s | 29 | 654 | 862 | 966 | 1,029 | 1,070 | 1,100 |
| 30 s | 0 | 341 | 654 | 810 | 904 | 966 | 1,011 |
| 60 s | 0 | 0 | 29 | 341 | 529 | 654 | 743 |

  As a share of the message, with 96 tones per word at width seven: a 3 dB margin covers one loss of 0.48 to 0.49 and a 13 dB margin 0.94 to 0.95 for up to seven words; 0.24 and 0.47 at eight words; 0.12 and 0.24 at 16 and 28; 0.03 and 0.06 at 64. The ideal is 0.50 and 0.95 ([RC §2.7][rc-27]; CALC Table C).
- **Gates** `[derived]`. CALC applied seven gates to a copy of the real placement arithmetic. No word was lost. With 1,280 tones per word the worst word stayed within 0.4 dB of the average energy lost; with 96 tones of 1.28 s it needed up to 7.78 dB where the average loss is 3.01 dB ([CALC §2][calc-2]; section 4). Under each of the four gates calculated for 96 tones of 1.28 s, the worst word of the present groups needed 0.2 to 1.8 dB more margin than the same word sent unstriped (section 4). IC's idealised version, a plain round robin inside each group, lost a whole word in 3.6 to 6.7 % of sampled half-off gates. That figure is not the modem's (section 13, row 4).
- **Receiver.** History as long as the widest group, and a delay of one group. Only the sender knows the word count `[code]`, so the receiver keeps one cursor per width from the profile's maximum down to one: up to seven layouts ([RC §2.8][rc-28]; section 6).

### 3.3 Whole-message block layouts

**Within half a decibel of perfect balance for one contiguous loss of half the airtime at every length tested. The layout depends on the length, and each regular form has gate periods that erase a word.** The sweep over lengths was run for a loss of half the airtime only. Losses of 25 and 75 % were computed for 16 and 32 words (section 4), and larger losses for the one-per-stripe form of section 3.4 only, where the deficit of one symbol costs 0.66 dB at 90 % lost and 1.07 dB at 95 % for 128 symbols.

| Layout | Rule | Worst shortfall over 2 to 130 words, half the airtime lost | Gather |
|---|---|---|---|
| Row-column | Slot `t` carries word `t mod W` | 0.00 dB at every length | Index is arithmetic |
| Bit reversal, pruned to the length | Slots in bit-reversed index order, skipping addresses beyond the length | 0.28 dB at 105 words | One mother table; index serial or in about `log2` steps |
| Golden step | Symbol `i` goes to slot `i·p mod N`, `p` near the golden section of `N` and coprime with it | 0.43 dB at 4 words | One formula per `N` |
| Row-column, each stripe rotated by a golden-ratio offset, no key | | 0.07 dB at 2 words | |
| Diagonal | Slot `j` of frame `k` carries word `(k − j) mod W` | Swept only with the span capped at 32 words | The tail-wrapped stream of section 3.5 |

Discrepancy of one word's positions, in symbols `[derived]` ([IC §5.3][ic-53]):

| Symbols per word | Equal spacing | Golden ratio | Bit reversal (prefix) | Random: median / 95th percentile |
|---:|---:|---:|---:|---:|
| 32 | 1.00 | 2.21 | 1.00 | 6.7 / 9.5 |
| 128 | 1.00 | 2.66 | 1.00 | 13.5 / 19.9 |
| 512 | 1.00 | 3.36 | 1.00 | 27.7 / 39.3 |
| 1,280 | 1.00 | 3.38 | 1.75 | 42.7 / 65.3 |

- **What holds at every length** ([IC §4.4][ic-44]). Row-column: exact balance of every word in every window, for any `W` `[derived]`. Golden ratio: for any `n` consecutive code symbols, at most three gap lengths (the [three-gap theorem][src-threegap], `[proven]`, tool summary), gaps between 0.447 and 1.894 of the ideal for every `n` to 4,096, and a discrepancy never above 4.29 symbols `[derived]` ([IC §5.1][ic-51]). The [golden interleaver patent][src-golden] (tool summary) states the aim of spreading bursts whatever their length `[documentation]`. Bit reversal: prefix gaps between 0.50 and 2.00 of the ideal; in an arbitrary window two points can nearly coincide (0.001 to 0.03 of the ideal), so it balances a loss for any word but keeps copies apart only when they are a prefix `[derived]` ([IC §5.2][ic-52]). Pruning keeps a valid permutation at every length; a bound on the pruned spread exists with conditions ([Mansour][src-mansour], tool summary, incomplete) ([IC §4.1][ic-41]).
- **A limit in principle.** A placement that must be good for every prefix at once cannot have bounded discrepancy and pays an amount of order `log n`; one designed for a single known `n` can have discrepancy 1 `[proven, second-hand, not opened]` ([IC §5.3][ic-53]).
- **Gates.** Each form has resonant periods (section 4).
- **Receiver.** `W·n` symbols of memory per end. No word can be decoded before the last stripe of the message has arrived `[review inference]` ([IC §7.5][ic-75]). The receiver must know the length: 130 layouts if the start is known, 8,515 with late entry, one if both ends are observed (section 7.2).

### 3.4 Pseudo-random layouts

**A uniformly random layout guarantees nothing and is the worst whole-message layout for one contiguous loss. One symbol of every word per stripe, in pseudo-random order, matches the regular layouts for a contiguous loss to within one symbol. Neither showed a resonance.**

- **Uniform pseudo-random permutation of all slots.** Statistical only. A loss of half the airtime costs the worst word up to 2.15 dB over the lengths 2 to 130 (one seed); the discrepancy of a word's positions grows like `1.2·√n` (table above) ([IC §5.3][ic-53]).
- **One symbol of each word per stripe, pseudo-random order in the stripe.** After one contiguous loss of a share `f` the worst word keeps at least `n − ⌈f·n⌉ − 1` symbols, one fewer than a row-column layout: at most 0.07 dB at half lost for every length from 2 to 130 `[derived]` (scripts F and G). CALC's model of one group as long as the message, built from the modem's own stripe arithmetic, gives the same counts with 96 tones per word:

| Share lost | IC: 128 symbols per word | CALC Table B, `whole`, less the ideal: 96 tones per word |
|---|---|---|
| 25 % | 0.05 dB (95 of 96 kept) | 0.06 dB (71 of 72) |
| 50 % | 0.07 dB (63 of 64) | 0.09 dB (47 of 48) |
| 75 % | 0.14 dB (31 of 32) | 0.19 dB (23 of 24) |
| 90 % | 0.66 dB (11 of 12.8) | 0.79 dB (8 of 9.6) from seven words up; 0.28 dB (9 of 9.6) for two and four |
| 95 % | 1.07 dB (5 of 6.4) | Not tabulated |

  The two agree. The deficit of about one tone costs more decibels as the share lost grows, because fewer tones remain, and more with 96 tones than with 128.
- **Under a gate or a scattered loss** the one-per-stripe form behaves like `n` nearly independent trials, with the worst word typically two to three standard deviations, each `√(n·f(1 − f))` symbols, below the mean `[review inference]` ([IC §6.3][ic-63]). Sections 4 and 5 give the figures. For words of few long tones the draw has a visible price. In CALC's whole-message model with 96 tones of 1.28 s, the worst word needed 0.2 to 1.1 dB more margin than an unstriped word under each of four gates, and with 1,280 tones of 16 ms at most 0.1 dB more `[derived]` ([CALC §2][calc-2], Table E; section 4).
- **A parallel from block fading.** [Boutros, Calvanese Strinati and Guillén i Fàbregas][src-boutros] (2004, opened) study turbo codes over independent Rayleigh fading blocks with coherent detection. The diversity of a code of rate `R` over `n_c` equal blocks, the number of blocks in which a codeword has nonzero weight, is at most `1 + ⌊n_c(1 − R)⌋` whatever the interleaver `[bound, second-hand]`. IC reads this as an erasure statement, and the reading is IC's own: such a code can lose at most `⌊n_c(1 − R)⌋` whole blocks. Assigning code symbols to blocks at random does not guarantee full diversity `[proven for that ensemble]`, although it performs well at word error rates above about `10^-5` `[simulated]`. Random assignment loses the guarantee, not the typical performance. Only the combinatorial lesson transfers to this modem `[review inference]` ([IC §6.2][ic-62]).
- **Receiver.** As for section 3.3. The order comes from a generator: one permutation per `N` for the uniform form, one order per stripe for the other.

### 3.5 Stream (convolutional) layouts

**One layout at every length and about half the memory of a block interleaver. The span is fixed in advance, a finite message pays a flush as long as the full delay, and a loss longer than the span erases whole words.**

- **Theory** `[proven]`. Ramsey gives four realisations, each a tapped shift register with a commutator, whose delay and combined storage are about `n1·n2` symbols, for example `(n2 − 1)(n1 + 1)` for his type III. His theorems 8, 9 and 11 show that no interleaver of any kind separates every `n2` consecutive channel symbols by `n1` for less. Block interleavers are a special case ([IC §3.1][ic-31]).
- **Fielded forms** `[standard]`. DVB-S ([ETSI EN 300 421][src-dvbs], clause 4.4.2, opened) uses 12 branches, branch `j` a first-in first-out register of `17·j` bytes, over 204-byte packets: 1,122 bytes of memory at each end and a delay of 2,244 bytes, with any 12 consecutive channel bytes at least 203 apart at the input `[derived]`. The optical standard [CCSDS 142.0-B-1][src-ccsds] (section 3.9, opened) uses `N` rows, row `i` a register of `i·B` symbols, with `N` and `B` agreed out of band ([IC §3.2][ic-32]).
- **Memory against a block interleaver** `[derived]`. 0.458 of a row-column block interleaver for DVB-S and 0.472 for a CCSDS example with `N = 18`, `B = 840` ([MathWorks page][src-mathworks], tool summary), counting one buffer per end. Sources say one half ([ETSI TS 102 584][src-dvbsh], clause 10.2; a [Wikipedia article][src-wiki-burst]) or one quarter (background of [US patent 7,024,597][src-us7024597]), according to how the block interleaver is counted ([IC §3.3][ic-33]).
- **Synchronisation.** The receiver's commutator must be in step with the sender's: `I` phases for `I` branches. The fielded systems remove them with framing (section 9). Without markers the phase has to be tied to something the receiver already searches, such as the word-slot timing `[review inference]` ([IC §3.4][ic-34]).
- **The flush** `[standard]`. After the last data symbol the CCSDS interleaver runs a further `B·N·(N − 1)` steps, the full end-to-end delay, whatever the message length: 257,040 symbols in the example, or 68 codewords at 16 pulse positions `[derived]`. A message of `W` words through a stream of span `S` word periods therefore occupies `W + S − 1` word periods. If the empty slots carry power, the share of energy spent on fill is `(S − 1)/(W + S − 1)` `[derived]` (script D):

| Span `S` in words | 7 words | 16 words | 32 words | 130 words |
|---:|---:|---:|---:|---:|
| 7 | 46 % | 27 % | 16 % | 4 % |
| 16 | 68 % | 48 % | 32 % | 10 % |
| 32 | 82 % | 66 % | 49 % | 19 % |
| 130 | 95 % | 89 % | 80 % | 50 % |

  With the span equal to the message the fill costs 2.87 dB at 16 words and 2.99 dB at 130. If the fill is silent no energy is wasted, but the airtime nearly doubles and the head and tail are thinned, not quiet in whole word slots, which bears on a receiver that closes a message on scored quiet `[review inference]` ([IC §3.5][ic-35]).
- **What a fixed span does** `[derived]` (script E; for silent fill the share is of the longer airtime):

| Stream layout, 16 words | Loss of 25 % | Loss of 50 % | Half-off gates erasing a word |
|---|---|---|---|
| Span 7, silent fill | Worst word keeps 21 %: 6.0 dB | Words erased | 444 of 12,408 |
| Span 16, silent fill | 2.3 dB | Worst word keeps 3 %: 12 dB | 16 of 12,800 |
| Span 7, tail wrapped | 2.5 dB | Words erased | 205 of 12,040 |
| Span 16, tail wrapped (the diagonal) | 0.05 dB | 0.07 dB | 16 of 12,040 |

  A stream of fixed span protects against losses shorter than its span, at every length and with one layout, and against nothing longer ([IC §3.7][ic-37]).
- **Wrapping the tail into the head** uses no extra airtime and turns the stream into a block layout. With the span equal to the message it is the diagonal of section 3.3. It depends on the length only in the first `S − 1` frames; later frames are the same for every length `[derived; review inference]`. With the span capped at 32 word periods, a loss of half the airtime erases a word at every length from 64 to 130 words, and at 63 words the shortfall is 15 dB (script G). IC did not search the literature on such layouts ([IC §3.8][ic-38]).
- **Receiver.** `M·I(I − 1)/2` cells per end for `I` branches stepping by `M`, and a delay of `M·I(I − 1)`. In the modem's terms, `S` words of history whatever the message length: 35,840 rows for 7 words of 20.48 s and 163,840 for 32 `[derived]` ([IC §7.5][ic-75]). No length is needed. One layout, and one gather table for every length and start.

### 3.6 Helical layouts

**Reported to need synchronisation only modulo the codeword length. Memory and delay are not established here.** [US patent 4,559,625][src-helical] (Berlekamp; tool summary of the first part) interleaves codewords of length `n` to a depth `i < n` so that corresponding symbols of successive codewords are a fixed number of symbol intervals apart `[documentation]`. It states that synchronisation is needed modulo `n`, not `n × i`, and that a detected error can mark the next channel symbol as an erasure. The abstract gives the delay at depth `n − 1` as `2(n − 1)n`; the tool summary of the body gives another expression, and the two were not reconciled. The depth is restricted to one more or one less than the codeword length `[second-hand]`. IC computed no contiguous-loss or gate figure for it ([IC §3.6][ic-36]).

## 4. Resonance between a regular layout and a periodic loss

**Every regular deterministic layout tested has gate periods at which some word loses every symbol while the message keeps half its energy. Layouts ordered pseudo-randomly showed none.** The table is IC's, whole `[derived]` (script E): messages of 16 and 32 words of 128 symbols; where two counts are given, the first is for 16 words.

| Layout | Contiguous outage 25 / 50 / 75 % of airtime (dB) | Gate 50 %: patterns erasing a whole word | Gate 50 %: median / 99th percentile / worst (dB) |
| --- | --- | --- | --- |
| Word-serial, no interleaving | words erased | 34 to 39 % of patterns | — |
| Stripes within groups of at most 7 (idealised) | words erased | 3.6 to 6.7 % | — |
| Row-column over the whole message | 0.00 / 0.00 / 0.00 | 48 of 12,040; 80 of 12,840 | 0.08–0.09 / 1.25–1.76 / whole word |
| Pruned bit reversal (power-of-two sizes) | same as row-column | same | same |
| Golden relative-prime step | 0.05–0.14 / 0.07 / 0.14–0.28 | 40; 23 | 0.21–0.25 / 1.4–3.0 / whole word |
| Row-column with golden-ratio rotation of each round (no key) | 0.05 / 0.07 / 0.14 | 8; 15 | 0.16–0.21 / 1.4–1.5 / whole word |
| Diagonal (tail-biting stream, span = message) | 0.05 / 0.07 / 0.14 | 16; 24 | 0.11–0.13 / 1.2–1.6 / whole word |
| Uniform pseudo-random permutation (2 seeds) | 0.6–0.8 / 1.2–1.3 / 1.8–2.8 | none | 0.69–0.85 / 1.4–1.5 / 1.9–2.2 |
| One symbol of each word per round, pseudo-random order in the round (2 seeds) | 0.05 / 0.07 / 0.14 | none | 0.28–0.42 / 1.25–1.35 / 2.1–2.4 |

For gates off three quarters of the time the pseudo-random layouts again lost no whole word. Their median, 99th-percentile and worst shortfalls were 0.6–0.9, 2.3–2.5 and 3.6–4.6 dB (one per stripe) and 1.3–1.6, 2.6–3.0 and 3.3–4.9 dB (uniform). The regular whole-message layouts lost a word in 0.3 to 1.5 % of those patterns, against 0.07 to 0.6 % at half off ([IC §6.3][ic-63]).

**IC's reading** `[review inference]`.

- The plainest case is the row-column layout under a gate period of two slots, which removes every second tone and, when `W` is even, every second word. The golden layouts resonate at periods related to their step.
- For the copies of one symbol the same holds in principle. For two copies, a gate period equal to their separation is fatal. For `L` copies, a standard theorem on simultaneous approximation gives a gate frequency of at most `Q^(L−1)` cycles per airtime at which all copies fall inside `2/Q` of a period `[proven]`. For two to four copies the resonant periods are long and physically plausible. With a pseudo-random placement, the chance that a gate fixed in advance removes all `L` copies is about the off share to the power `L` for fast gates ([IC §5.4][ic-54]).

**This note's reading of the table.** A regular layout is the better one at a typical gate (median 0.08 to 0.25 dB against 0.28 to 0.85 dB) and the worse one at a resonant gate, where its loss is total.

**Limits.**

- The search is a finite sample, not a proof: every whole period from 2 to 512 slots and a grid of other periods up to the airtime, eight phases each, about 12,000 to 12,800 patterns per case; two off shares; two message sizes; one word size; two seeds. No whole-word loss in the sample does not prove there is none ([IC §13][ic-s13]).
- No published source addressing this resonance was found, and no search was aimed at it directly ([IC §14][ic-s14]).
- Nothing here says that gates at the resonant periods occur on a real path, or how often.
- The row "stripes within groups" is an idealised model without the modem's rotation, lane permutations or balanced tail groups.
- Perfect balance against every gate is impossible in principle: for two colours on `N` positions some arithmetic progression is always unbalanced (Roth 1964; Matoušek and Spencer 1996, both named on a [Wikipedia page][src-wiki-disc] read as a tool summary). The order of that imbalance, `N^(1/4)`, is given from the reviewer's memory. It is small against the symbols in a word, so near-perfect balance is not ruled out.

**The calculations beside it.** CALC Table E applies named gates to four layouts, at the worst phase. The tables give the margin in dB that the worst word needs, for 4, 16 and 64 words; "none" means a word keeps no tone `[derived]` ([CALC §2][calc-2]). First, words of 96 tones of 1.28 s:

| Gate | Average loss | Each word unbroken | Present groups of at most 7 | One group as long as the message | Plain round robin |
|---|---:|---:|---|---|---|
| 40 s on, 20 s off | 1.76 | 2.04 | 2.26 / 2.34 / 2.34 | 2.26 / 2.66 / 3.10 | 2.04 / 2.04 / 2.04 |
| 7 s on, 3 s off | 1.55 | 2.66 | 3.49 / 3.80 / 3.49 | 3.49 / 3.80 / 3.69 | 2.58 / 2.75 / 2.58 |
| Half off, period of one stripe of 4 words, 5.12 s | 3.01 | 6.02 | 7.04 / 7.78 / 7.27 | 7.04 / 7.04 / 7.04 | none / none / none |
| Half off, period of one stripe of 16 words, 20.48 s | 3.01 | 3.59 | 4.26 / 4.38 / 4.38 | 4.26 / 4.38 / 4.38 | 6.02 / none / none |

Then words of 1,280 tones of 16 ms:

| Gate | Average loss | Each word unbroken | Present groups of at most 7 | One group as long as the message | Plain round robin |
|---|---:|---:|---|---|---|
| 2 s on, 5 s off | 5.44 | 5.77 | 5.80 / 5.80 / 5.80 | 5.80 / 5.64 / 5.80 | 5.74 / 5.53 / 5.49 |
| 7 s on, 3 s off | 1.55 | 1.67 | 1.68 / 1.69 / 1.68 | 1.68 / 1.63 / 1.69 | 1.67 / 1.58 / 1.57 |
| 3 s on, 1 s off | 1.25 | 1.39 | 1.35 / 1.35 / 1.35 | 1.35 / 1.36 / 1.46 | 1.32 / 1.29 / 1.29 |

**For a word of few long tones, striping needs more margin than no striping under every gate calculated** `[derived]` ([CALC §2][calc-2]).

- **Against the unbroken word.** With 96 tones of 1.28 s the present groups need 0.2 to 1.8 dB more and the whole-message layout 0.2 to 1.1 dB more, in each of the four gates (*derived here*, by subtraction from the unbroken column: 2.26 − 2.04 up to 7.78 − 6.02, and 2.26 − 2.04 up to 3.80 − 2.66). CALC gives the reason: a word sent on its own is long against the gate and samples it evenly, and a striped word meets it one tone at a time, at phases set by the stripe order.
- **Between the two striped layouts** the difference goes either way. The whole-message layout needs 0.8 dB more than the groups at 40 s on and 20 s off with 64 words (3.10 against 2.34), and 0.2 dB more at 7 s on and 3 s off with 64 words (3.69 against 3.49). It needs 0.7 dB less at the 5.12 s period with 16 words (7.04 against 7.78), and the same at the 20.48 s period.
- **A wider layout has a longer stripe.** A stripe lasts the number of words striped together times the tone: 9 s for seven words of 1.28 s tones and 82 s for 64 (*derived here*: 7 × 1.28 = 8.96 and 64 × 1.28 = 81.92). A fade of tens of seconds is long against the first and short against the second. In the whole-message layout of 64 words such a fade therefore reaches each word as single tones at phases set by the stripe order, which is the scattered case of section 5 (inference of this note). CALC's figure for it is the first row: the worst of 64 words needs 3.10 dB where the average loss is 1.76 dB.
- **With 1,280 tones of 16 ms** the three layouts are within 0.2 dB of one another, and every layout in the table stays within 0.4 dB of the average loss.
- **An unmixed round robin** matches the unbroken word at the first gate and is within 0.1 dB of it at the second. At the last two, where the gate period equals a stripe period, it loses a whole word. The modem's hashed order lost no word in CALC's seven gates.
- **What the figures are.** They count tone slots at the worst phase, with every slot that a gate edge touches counted as lost. They are not decoding probabilities. Striping still wins against a loss as long as a word (section 3.2; CALC Tables B and C).

**Against IC's table.** The two sets agree in kind. An unmixed round robin loses whole words when the gate period matches the stripe; the modem's hashed order did not, in CALC's seven gates. The sizes look different because of the counting rule of section 1. CALC counts every touched slot as lost, so its unbroken word shows the loss actually realised: 6.02 dB at the 5.12 s period, where the word keeps one tone in four, and 3.59 dB at the 20.48 s period, where it keeps 42 of 96, a loss of about 56 % (*derived here*: 96 × 10^(−0.359) = 42). Against that column the layouts' own share is 1.02 to 1.76 dB at the first of these gates and 0.67 to 0.79 dB at the second (*derived here*: 7.04 − 6.02, 7.78 − 6.02, 4.26 − 3.59, 4.38 − 3.59). The first belongs beside IC's gates that are off three quarters of the time, where the one-per-stripe layout had a median of 0.6 to 0.9 dB and a worst case of 3.6 to 4.6 dB. The second is nearer IC's half-off gates, where that layout had a median of 0.28 to 0.42 dB, a 99th percentile of 1.25 to 1.35 dB and a worst case of 2.1 to 2.4 dB. Each lies between IC's median and its worst case, for words a third larger. IC sampled gates that are off half and three quarters of the time only, so the first two CALC gates have no counterpart in its table.

## 5. The statistical cost of random placement

**A pseudo-random order avoids resonance and pays instead in the spread between words. The cost depends on how many tones a word has left, so it grows with the margin in use and falls with the number of tones per word. IC and CALC agree to within one tone wherever they overlap.**

**IC's figures** ([IC §6.4][ic-64], script F) `[derived]`: a uniformly random layout of the whole message; any loss pattern fixed without knowledge of the layout; the surviving symbols of the worst of 130 words that is exceeded with 99 % probability. The last column is the guaranteed figure for a one-per-stripe layout under one contiguous loss.

| Symbols per word | Lost fraction (margin) | Mean surviving | Random: worst word, shortfall | One per round: worst word, shortfall |
| ---: | --- | ---: | --- | --- |
| 32 | 50 % (3 dB) | 16 | 6, 4.3 dB | 15, 0.28 dB |
| 32 | 75 % (6 dB) | 8 | 0, word lost | 7, 0.58 dB |
| 128 | 50 % | 64 | 43, 1.7 dB | 63, 0.07 dB |
| 128 | 75 % | 32 | 15, 3.3 dB | 31, 0.14 dB |
| 128 | 90 % (10 dB) | 12.8 | 2, 8.1 dB | 11, 0.66 dB |
| 128 | 95 % (13 dB) | 6.4 | 0, word lost | 5, 1.07 dB |
| 1,280 | 50 % | 640 | 573, 0.5 dB | 639, 0.01 dB |
| 1,280 | 90 % | 128 | 89, 1.6 dB | 127, 0.03 dB |
| 1,280 | 95 % | 64 | 37, 2.4 dB | 63, 0.07 dB |

**CALC's figures** ([CALC §4.2][calc-42]) `[bound]`: one tone of every word per stripe, in an order drawn independently for each stripe; a loss scattered at the scale of single tones that does not depend on the placement; worst-word shortfall exceeded with probability at most 10⁻³. The bound rests on a proven result (Hoeffding 1956, as cited by the program) that a loss taking the same share of every stripe is the worst such pattern ([CALC §4.1][calc-41]).

| Loss of the message | 96 tones per word, 4 words | 96 tones, 64 words | 320 tones, 64 words | 1,280 tones, 64 words | 3,200 tones, 64 words |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 dB | 0.90 dB | 1.19 dB | 0.57 dB | 0.27 dB | 0.17 dB |
| 3 dB | 1.91 dB | 2.35 dB | 1.15 dB | 0.54 dB | 0.33 dB |
| 6 dB | 3.82 dB | 4.79 dB | 2.06 dB | 0.96 dB | 0.58 dB |
| 10 dB | 9.82 dB | none | 4.26 dB | 1.73 dB | 1.04 dB |
| 13 dB | none | none | 7.28 dB | 2.76 dB | 1.56 dB |

"None" means a word left with no tone is more likely than 10⁻³. For a worst-word shortfall of at most 1 dB a word needs 124 to 216 tones left at half the message lost and 213 to 371 at nine tenths lost, for 2 to 128 words.

**The two side by side.** The headline figures differ because the conditions differ:

| Condition | IC §6.4 | CALC §4 |
|---|---|---|
| Layout | Any symbol in any slot | One tone of each word per stripe, random order in the stripe |
| Loss | Any fixed pattern, contiguous included | Scattered at the scale of single tones |
| Distribution | Hypergeometric | Binomial, as an upper bound |
| Probability the figure is exceeded | 1 % | 0.1 % in the summary; 1 % also in the [output][calc-scatter] |
| Sizes | 32, 128, 512, 1,280 symbols; 16 and 130 words | 32 to 3,200 tones; 2 to 128 words |

At the same probability and the sizes both computed, tones kept by the worst word and its shortfall `[derived]`:

| Tones per word | Share lost | IC, 16 words | CALC at 1 %, 16 words | IC, 130 words | CALC at 1 %, 128 words |
|---:|---|---|---|---|---|
| 32 | 50 % | 7, 3.59 dB | 7, 3.60 dB | 6, 4.26 dB | 6, 4.27 dB |
| 32 | 75 % | 1, 9.03 dB | 1, 9.05 dB | word lost | none |
| 1,280 | 50 % | 584, 0.40 dB | 584, 0.41 dB | 573, 0.48 dB | 574, 0.48 dB |
| 1,280 | 75 % | 272, 0.71 dB | 272, 0.73 dB | 263, 0.85 dB | 264, 0.86 dB |
| 1,280 | 90 % | 96, 1.25 dB | 95, 1.29 dB | 89, 1.58 dB | 89, 1.58 dB |
| 1,280 | 95 % | 41, 1.93 dB | 40, 2.05 dB | 37, 2.38 dB | 37, 2.39 dB |

No disagreement was found. The differences of one tone are those expected between a hypergeometric count and its binomial bound, and between 130 and 128 words. CALC's "3 dB" is 50.1 % arriving, not 50 %.

**What follows.**

- The one-per-stripe layout escapes this cost only for a loss that removes whole stripes. Under a scattered loss it pays nearly the same as the uniformly random layout: IC's script notes that it then has at most the binomial spread, within a few per cent of the random column, and CALC's bound is that case. IC's summary attaches the cost to "a fully random layout", which can be misread (section 13, row 7).
- The larger the margin, the fewer symbols a word keeps after a loss that uses it up. At a 13 dB margin a word of 128 symbols is left with about 6, and one symbol more or less is 1 dB `[review inference]` ([IC §6.4][ic-64]).
- **A count of surviving tones understates the cost when few are left**, because the tones must also tell the words apart. With five-bit labels at 32 tone positions and 95 % of a word lost, a word of 96 tones keeps five. The share of their energy that separates the true word from its nearest rival is then 2.2 dB below all of it at the median and 4.0 dB in one case in ten, against 0.74 dB with nothing lost, and in 4.3 × 10⁻⁴ of draws some rival agrees on every surviving tone, so that no power separates the two. A word of 128 tones keeps six: 3.0 dB at the median, ambiguous in 7 × 10⁻⁵ of draws. A word of 32 tones keeps two and is ambiguous in 69 % of draws, or in 21 % with six-bit labels at 64 positions. With 1,280 tones the effect stays within 0.3 dB of the baseline at the median, and at half lost it is at most 0.5 dB over the baseline at every size `[derived]` ([CALC §5.2][calc-52], [§5.3][calc-53]; [output][calc-labels]). These figures are geometry for random draws of the label equations with a uniformly random subset of tones surviving. They are not failure rates, and they do not depend on the layout across words ([CALC §5.4][calc-54]).
- A regular layout does not pay this cost and has the resonances of section 4 instead.
- A few parity words across the message reduce the shortfall for a long message of few-tone words and do not remove it. For 64 words of 96 tones the best gain is 0.84 dB at 3 dB lost and 2.43 dB at 6 dB lost, and for 16 words 0.28 and 1.60 dB. For four words every parity word costs more than it recovers at 3 dB lost. For 64 words of 1,280 tones the best gain is 0.06 to 0.53 dB `[derived]`, under an approximation of independent word failures that is not a bound ([CALC §4.3][calc-43]).

## 6. What the present receiver pays

**Every width the receiver must consider is paid for in search work, sensitivity, memory and listening time. Of the six published throughput results, the repository states that five come from an earlier receiver, an earlier search or earlier wire layouts, and for the sixth RC gives no statement. No measurement of the present multi-width receiver at its widest history was found in the parts of the repository that RC read.** All from [RC §2.8][rc-28]; rules are `[code]` and figures `[derived]` unless marked. The row sizes in bytes are from the [RC script output][rc-out], section 5.

| Cost | Rule | Figures |
|---|---|---|
| Layouts and address banks | One cursor and one address cache per width, from the profile's maximum down to one, over one shared spectral history. The workspace budget charges `width + 1` code banks per address and detector rows for `tones × (width + 1)` | Up to seven layouts |
| Clock-slope trials | For each width: one trial while the slip across that width's span is at most half a projection step, then an odd grid of 3 to 11. The total is the sum over widths | At 0, 20 and 100 parts per million: 7, 13, 25 for 40 copies of 16 ms tones; 7, 7, 11 for 7 copies; 7, 9, 19 for the 26 December waveform at width seven; 4, 12, 32 for ten looks with 50 copies at width four |
| Admission cutoff | Raised for `windows × search count` against a baseline. On satellite calendars the squared threshold also rises by `2 ln 7` for the seven public profiles `[documentation]` | RC gives no figure for the rise of the cutoff. It concludes that more widths cost sensitivity as well as work |
| Energy requirement, a documented cost of wider striping | RC reports it apart from the cutoff rule and does not say which mechanism caused it. The validation record says "Stronger interleaving has a cost" `[documentation]` | The preset for 450 MHz, 40 W and 200 dB of loss rose from 28 to 30 copies, 153.6 s per word, and one indoor-loss case no longer qualifies `[documentation]` |
| Spectral history | `span + 1024 × look + 4 × tone + span/2500` samples, one row per hop. A row holds one power per tone position and two statistics, for each frequency window: 136 bytes for the 32-position bank, 264 for the 64-position bank | With six windows: 39,967 rows, 31 MiB (2²⁰ bytes) for 40 copies of 16 ms tones; 130,180 rows, 101 MiB for ten looks with 50 copies; 28,075 rows, 42 MiB for the 26 December waveform at width seven. Other workspace terms are not included |
| Planner work | `starts × addresses × search count × windows`, times rows per word, plus a shared projection term. Each satellite calendar must fit work 1.0 on a hardware-independent scale, and at most seven are kept | — |
| Listening after the data | A missing lane inside an admitted group is uncertain and cannot certify quiet, so the receiver exhausts the widths that could follow | Seven word periods for one or two quiet slots and nine for five, at width seven: 143.36 s and 184.32 s for 20.48 s words `[documentation]`; 1,105.92 s for the 26 December waveform at width seven against 614.4 s at width one |
| Loss of lock | A physical input discontinuity resets the lock | — |

Throughput evidence `[documentation]`, in receiver seconds per second of input, on a Ryzen 5 PRO 5650U with 24 receiver workers unless stated. A value below one keeps up.

| Measurement | Result | Limit the repository states |
|---|---|---|
| 40 copies at 62.5 baud, six frequency windows | 0.628 and 0.738 | The earlier two-layout receiver |
| 66 copies, six windows | 0.674 and 0.887 | The same |
| 66 copies, six windows, at the original seven-width aperture of 236.544 s | 1.484: 4.95 s of backlog in 10.24 s | The earlier search, before the present history bounds |
| The same case, later run | 0.772 mean, 0.965 worst | Earlier wire and receiver layouts |
| The same geometry on an EPYC 9355 with a Blackwell graphics processor, Automatic | 0.1511 | Earlier wire and receiver layouts |
| Blind search of seven calendars for the AO-7 B relay | 0.583 mean over five short intervals, range 0.477 to 0.716, with other jobs running | None stated; RC does not say which receiver it was |

RC gives two figures for each of the first two rows without naming them. Of those rows the guide says they "do not qualify the current search cost", and of the next three that none qualifies the present receiver's full multi-width search. The 35,840-row budget appears to have been set so that the stress case fits the laptop processor `[review inference]`: under the present rule 66 copies give width four and a span of 135.17 s, where the stress case used 236.544 s. **No current measurement of the complete multi-width receiver at its widest history was found.** That is a statement about what RC read. RC read the modem guide and the validation record in part: the guide's sections on preferred rates, the signal-processing workspace and hopping were not read, nor most of the validation record, including its entries "Fixed-dial Matrix reception" and "One-way relay planning and receive windows" ([RC §9][rc-9]). From what was read, how near the present receiver stands to one second per second is not known.

## 7. What a longer span would cost

**The spectral history and the blind search grow with the span. The arithmetic after the tone energies does not matter at these sizes.**

### 7.1 History, memory and delay

Holding a whole message of 20.48 s words at 4 ms a row, 5,120 rows per word `[derived]` ([IC §7.5][ic-75], script H):

| Words held | Rows | Seconds | Multiple of 35,840 rows | History term, *derived here* |
|---:|---:|---:|---:|---:|
| 7 | 35,840 | 143.4 | 1.00 | 28 MiB |
| 16 | 81,920 | 327.7 | 2.29 | 64 MiB |
| 32 | 163,840 | 655.4 | 4.57 | 128 MiB |
| 64 | 327,680 | 1,310.7 | 9.14 | 255 MiB |
| 130 | 665,600 | 2,662.4 | 18.57 | 518 MiB |

- **The last column** is rows × six windows × 136 bytes, RC's row size for the 32-position bank: 35,840 × 816 bytes = 27.9 MiB. It scales one term of the workspace and assumes the row form does not change. IC had no row size.
- **The multiples hold for this profile only.** Other profiles have budgets up to 128,000 rows times the hop or 1,024 s. The receiver's real history is longer than the span: 39,967 rows where the span is 35,840.
- **A stream layout** holds its span whatever the message length (section 3.5).
- **Once timing and frequency are resolved** only the energies at the possible tone positions need be kept. IC took 256 positions per tone: 33 to 66 thousand bytes for a word of 128 tones at 8 or 16 bits a value, 4 to 9 million bytes for 130 words, and 43 to 85 million with 1,280 tones per word `[derived]`. RC's banks hold 32 or 64 positions, which makes these 8 or 4 times smaller: 0.5 to 2.1 and 5.3 to 21 million bytes (*derived here*: 4.26/8, 8.52/4, 42.6/8, 85.2/4).
- **The same lesson from a fielded system.** A soft deinterleaver for a symbol with `M` positions stores `M` values per symbol: 48 bits for 16 positions at 3 bits each `[documentation]` ([Downey, Shalkhauser and Bizon][src-downey], opened) ([IC §7.3][ic-73]).
- **For scale** `[standard]`: DVB-SH class 2 receivers hold 417,792 interleaver units of 126 bits in 256 Mbit, for interleavers up to 30 s; class 1 holds 6,528 units in about 4 Mbit, up to 240 ms. Both come to 4.86 bits of memory per stored code bit `[derived]` ([IC §7.1][ic-71]).
- **Delay.** With a whole-message layout no word can be decoded before the last stripe `[review inference]`. Listening after the data already grows with the width (section 6).

### 7.2 Layouts a blind receiver must be able to form

For at most 130 words and no markers `[derived]` ([IC §8.4][ic-84]):

| Kind of layout | Layouts |
|---|---|
| Depends on the length; start known | 130 |
| Depends on the length; the receiver may have joined late by whole words | 8,515 (length, missed words) pairs |
| Depends on the length; both the start and the scored quiet at the end observed | 1 |
| Stream with a fixed span | 1 at every length |
| Tail-wrapped stream | 1 for the interior frames; the first `S − 1` frames depend on the length |
| Present structure | One per width, up to 7 `[code]` ([RC §2.8][rc-28]) |

The count of 130 is the research brief's longest message. RC finds a text message is at most 84 words, for which the counts are 84 and 3,570 (*derived here*: 84 × 85 / 2).

**Testing more hypotheses raises the decision threshold.** In a generic model with one Gaussian statistic per hypothesis, an overall false-alarm probability of 10⁻³ and 90 % detection, the cost against a single hypothesis is 1.01 dB for 7, 2.16 dB for 130, 3.38 dB for 8,515 and 4.43 dB for a million `[modelled]` (script J). **This is a generic model, not the modem's detector**, and is given for scale. The real receiver does raise its cutoff with the number of trials (section 6).

### 7.3 What is shared across hypotheses and what is repeated

**Shared: the tone energies.** The spectral work is done once and every layout reads the same history ([IC §8.4][ic-84]; [RC §2.8][rc-28]). A layout that is a fixed permutation of slots adds no arithmetic. In matrix form the scores of one word are a fixed 0/1 matrix of 1,024 rows, with `32L` ones per row, times a block of tone energies with one column per timing or frequency hypothesis; a change of layout permutes the columns of that matrix. This counts operations and assumes nothing about the modem's implementation ([IC §9.1][ic-91]).

**Repeated per layout, in IC's count: regrouping and rescoring**, `W × 32L × 1,024` additions `[derived]` (script I):

| Message | One layout | 130 lengths | 8,515 pairs |
|---|---:|---:|---:|
| 16 words, 4 copies | 2.1 million | 2.7 × 10⁸ | 1.8 × 10¹⁰ |
| 130 words, 4 copies | 17 million | 2.2 × 10⁹ | 1.5 × 10¹¹ |
| 130 words, 40 copies | 170 million | 2.2 × 10¹⁰ | 1.5 × 10¹² |

The last two columns are upper bounds: every hypothesis is charged the full message. One word of four copies takes 131,072 additions. With 256 positions per tone, combining the copies of a label first brings that to 57,344, and a transform route does not help: 83,968 against 32,768 additions for one copy ([IC §9.2][ic-92]). Both comparisons assume 256 positions. They were not redone for the 32 or 64 positions of the coded waveforms (section 13, row 1), and there the second may reverse. With 32 or 64 positions in IC's own formulas, the transform route takes 16,384 or 24,576 additions against 32,768, and combining four copies first takes 35,840 or 38,912 against 131,072 (*derived here*: 32 × (P·log2 P + P) + 10,240, and 32 × 3 × P + 32,768, for P = 32 and 64; formulas from script I). These are counts from a formula used outside the case IC computed. Nothing was implemented or timed.

**Repeated per layout in the present receiver, and absent from IC's count:** a cursor, an address bank, detector rows, clock-slope trials and a share of the raised cutoff (section 6). IC's count is therefore a floor, for a receiver that already has timing, frequency and clock rate. The clock search grows with the span, because the slip across the span is what is searched. By the rule in [RC §7][rc-7] the slip in hops is `span × ppm / ((10⁶ − ppm) × hop)`, with `ppm` the clock error in parts per million, and the largest grid, 11 trials, covers 15 hops. *Derived here*: the widest present span, 1,024 s at an 8 ms hop and 100 parts per million, gives 12.8 hops and takes all 11 trials (1,024 × 100 / (999,900 × 0.008)); the same span at a 16 or 32 ms hop gives 6.4 or 3.2 hops and takes 7 or 5 trials, and the 143.36 s span at a 4 ms hop gives 3.6 hops and takes 5; 130 words of 20.48 s at a 4 ms hop give 13.3 hops at 20 parts per million and 66.6 at 100. The same reading of the rule reproduces RC's four trial counts of section 6. What the rule does beyond 15 hops was not read.

### 7.4 Decoding an outer code over the words

A field of 1,024 elements gives one code symbol per ten-bit word and codes up to 1,023 symbols long. For 130 data words `[derived]` ([IC §9.3][ic-93], script I): solving the erasures by elimination takes about 750,000 field operations; an `n log n` method about 2,100 for a code of 260 words; a route by Walsh transforms a fixed 102,400; written over bits, a 1,300 by 1,300 binary matrix times a vector. All are small beside the 17 million additions of scoring the words once. The asymptotically fast algorithms ([Lin, Chung and Han][src-lin], `O(n log n)`; [Didier][src-didier], `O(q log² q)`; both abstract only) matter for codes of tens of thousands of symbols, not here.

A receiver that scores all 1,024 candidates of a word holds the symbol reliabilities that soft-input decoders of an outer code take as input, so calling a word simply "erased" discards information `[review inference]`. What that is worth here is not established: the part of the [Koetter and Vardy patent][src-kv] read gives no figure in decibels, and one abstract records that such gains can be modest ([IC §9.4][ic-94]).

## 8. Summary by construction

IC's table, whole ([IC §10][ic-s10]), with a last column added for the present structure's figures from RC. Memory is per end, in symbols, for `W` words of `n` symbols. "Hypotheses" assumes at most 130 words and no markers.

| Construction | Guarantee and conditions | Memory | Added delay | Must the receiver know the length? | Layout hypotheses | Fixed gather shared across hypotheses? | Present structure (RC) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Word-serial (none) | none | one word | none | no | 1 | yes | Every case of width one. Worst word of 1,280 tones keeps 29 after a 20 s blackout and none after 30 s `[derived]` |
| Stripes within fixed groups | balance inside a group; an outage as long as a group erases words `[derived]`, `[documentation]` | one group | one group | group widths are searched `[documentation]` | per group | history shared | This is the present structure. Width at most 7; 743 of 1,280 tones kept after 60 s at width seven; a 13 dB margin covers 0.94 of a message of up to 7 words, 0.24 of 16 and 0.06 of 64; in RC's three examples a history of 39,967 rows and 31 MiB, 28,075 rows and 42 MiB, and 130,180 rows and 101 MiB, for one term; up to 7 layouts; 4 to 32 clock trials in RC's four examples; 7 to 9 word periods of listening at width seven `[code; derived]`. With 96 tones of 1.28 s the worst word needs 0.2 to 1.8 dB more margin than an unstriped word under each of four gates `[derived]` (section 4) |
| Row-column over the message | every word within one symbol of perfect balance for any contiguous outage, any `W` `[derived]`; total loss at resonant gating periods | `W·n` | whole message | yes | 130, or 8,515 with late entry, or 1 if both ends seen | index is arithmetic; energies shared | Not used across a message |
| Golden relative-prime | within 0.43 dB at every `W` for a half outage; gaps 0.447 to 1.894 of ideal for any word `[derived]`; resonant periods | `W·n` | whole message | yes (step depends on `N`) | as above | one formula per `N` | Not used |
| Pruned bit reversal | within 0.28 dB at every `W` `[derived]`; valid at every length; resonance at two slots | `W·n` | whole message | yes | as above | one mother table; index serial or logarithmic (Mansour) | Not used |
| S-random, dithered relative prime, polynomial, almost regular | pairwise spread at most `√(2N)` `[proven]`; nothing for longer outages | `W·n` | whole message | yes | as above | table or a few integers per `N` | Not used |
| Uniform pseudo-random | statistical only: 1.7 dB at 50 %, 8 dB at 90 % for 128 symbols, 130 words `[derived]`; no resonance found | `W·n` | whole message | yes | as above | one permutation per `N` | Only inside a word: the `32L` slots are in one keyed shuffle `[code]` |
| One symbol of each word per round, pseudo-random order | at most one symbol worse than row-column for a contiguous outage; binomial under gating; no resonance found `[derived]` | `W·n` | whole message | yes | as above | per-round order from a generator | The nearest family to the placement inside one group: one tone of each lane per stripe, the lanes rotated by a public hash, not shuffled by a key. A loss of half a group needs 3.10 dB against an ideal 3.01 dB with 96 tones `[derived]` |
| Convolutional, `I` branches | Ramsey separation `[proven]`; span fixed; longer outages erase words `[derived]` | `M·I(I − 1)/2` | `M·I(I − 1)`, and the same again as flush | no | 1 (plus `I` commutator phases if not tied to the slot grid) | yes, identical at every length and start | Not used |
| Tail-biting convolutional, span = message | as row-column for contiguous outages; resonant periods `[derived]` | `W·n` | whole message | only for the first `S − 1` frames | as row-column for the head | interior shared by all lengths | Not used |
| Helical | depth restricted to codeword length ± 1; synchronisation modulo `n` `[documentation]` | not established | `2(n − 1)n` at depth `n − 1` | no | `n` phases | yes | Not used |

The helical row is unverified ([IC §16][ic-s16], item 9). "Tail-biting" is IC's word for the tail-wrapped stream.

## 9. Finding the start and the length without a header

**The fielded systems read here do not search for the layout. They repeat a marker with every codeword or signal the interleaver's parameters. This modem sends neither, and nothing read suggests that the published methods for recognising an unknown interleaver reach a signal whose single symbols are far below the noise.**

- **Markers** `[standard]`. DVB-S routes its periodic synchronisation byte through the branch with no delay. CCSDS prepends a synchronisation marker to every interleaved codeword and constrains its parameters so that codeword boundaries coincide with the commutator cycle ([IC §3.4][ic-34]). The one search that covered patterns deliberately distributed to survive an interruption returned nothing ([IC §8.5][ic-85]).
- **Signalled or managed parameters** `[standard]`. CCSDS agrees `N` and `B` out of band. DVB-SH signals the delay of each of up to 48 interleaver taps; a receiver with less memory discards taps and checks that the remaining code rate is below 1. Receiver-side interleaver synchronisation is left to a later release of that guideline ([IC §7.1][ic-71], [§7.2][ic-72]).
- **Late entry in a fielded system** `[standard]`. The uniform-late profile of DVB-SH sends a large part of each codeword in a late burst, so that a receiver that has just tuned in can decode from that part alone in good conditions. With half the taps in the late part, decoding from it alone costs 5.3 dB. The trade is between tolerance of long interruptions and the ability of a late or memory-limited receiver to decode from a contiguous part `[review inference]` ([IC §7.2][ic-72]).
- **Locating a known pattern.** The optimum rule is a correlation with a correction for the random data around the pattern (Massey 1972) `[proven, second-hand]`. A pattern of length `N` can be located exactly when the window in which it may start grows no faster than exponentially in `N`, below a channel-dependent exponent ([Chandar, Tchamkerten and Wornell][src-chandar], abstract only) `[proven]` ([IC §8.1][ic-81]).
- **Synchronising from the code itself.** [Imad, Houcke and Douillard][src-imad] (2007, opened) slide a window over the stream and choose the offset with the fewest unsatisfied parity checks, adding nothing to the transmission; tested on codes of length 511 and rate 0.7, where soft decisions gain 0.6 to 0.7 dB over hard ones `[simulated]`. A code of very low rate has far more checks per information bit, so its own structure is in principle a strong statistic `[review inference]`. Nothing read tests this at symbol energies below the noise ([IC §8.2][ic-82]).
- **Blind recognition of interleaver parameters.** The published methods estimate a block interleaver's size, or a convolutional interleaver's period and depth, from the rank deficiency of matrices built from intercepted data; all `[second-hand]`, from one search summary. They are for an interceptor with many codewords of hard decisions at moderate error rates. In this modem a single tone is often far below the noise and only the sum over a word is detectable, and nothing read suggests the methods apply there. The family of layouts therefore has to be public and enumerable `[review inference]` ([IC §8.3][ic-83]).
- **What the modem does today** `[code]`. Only the sender knows the word count. The receiver tries each width and infers the end from scored quiet slots ([RC §2.4][rc-24], [§2.8][rc-28]). There is no word index, length or start marker ([RC §2.9][rc-29]).
- **Not examined.** IC did not examine whether a receiver that joins late can identify its position from the keyed address each word carries ([IC §8.4][ic-84]). RC confirms that each word keeps its own keyed address, mask, tone frequency and phase `[code]` ([RC §2.5][rc-25]) and found no test of a receiver joining a striped group late ([RC §8][rc-8]).

## 10. What this means for interruption tolerance and for the computational ceiling

All of this section is inference from the sections above. It proposes no design.

**Against the scales of the layout.** A stripe lasts the width times the tone, and a span the width times the word.

| Length of a loss | What the constructions do | What the receiver holds or searches |
|---|---|---|
| Shorter than a tone (16 ms to 1.28 s; thousands of seconds below 9 kHz) | Nothing, for a repeated loss much shorter than a tone: every tone is attenuated alike and no word falls short of another, in any layout ([CALC §4.4][calc-44]). A single loss of part of one coherently integrated interval is another case. It leaves the square of the share kept, so half an interval costs 6.02 dB where the energy lost is 3.01 dB `[derived]` ([CALC §1.2][calc-12], condition 1 and Table 5), and no layout changes that | — |
| Between a tone and a stripe (0.1 to 9 s at width seven) | Falls on single tones of whichever words hold those slots. A regular order shares it exactly but has resonant periods. A pseudo-random order has shown none and leaves the worst word short by an amount set by the tones it has left. For a word of few long tones that is more than the same word pays unstriped (item 2 below). The stripe lengthens with the width, to 82 s for 64 words of 1.28 s tones, so in a wider layout longer fades fall in this row | — |
| Between a stripe and the span | Every layout with one symbol of each word per stripe costs each word the same share, to within one or two symbols | A history as long as the span |
| Longer than the span (a word of 5 s, 20 s, 123 s or 1,024 s at width one; a group of up to 143, 287, 573 or 1,024 s today; the span of a stream) | Whole words are erased, and nothing in word-serial order, fixed groups or a stream rebuilds them | — |
| A large share of a message of several groups | Only a span equal to the message shares it among all words. The layout then depends on the length, or a stream pays the flush | The whole message in history; 130 or 8,515 layouts unless both ends are observed; decoding after the last stripe |
| Longer than the message | No arrangement of the message applies | — |

**For interruption tolerance.**

1. Balance, not pairwise spread, is the property to look for, and all the one-per-stripe layouts have it for one contiguous loss to within two symbols: plain row-column to within one, and the rotated, diagonal and pseudo-random forms one fewer (sections 3.4 and 4). Beyond that they differ only under periodic and scattered losses.
2. Widening a layout lengthens its stripe in proportion. At a width of 130 words a stripe lasts 2.08 s with 16 ms tones and 166 s with 1.28 s tones (*derived here*: 130 × 0.016 and 130 × 1.28). Repeated losses shorter than that fall in the second row of the table, where the count of tones per word decides the shortfall. CALC puts figures on it for 96 tones of 1.28 s. Under a gate of 40 s on and 20 s off, the worst of 64 words needs 3.10 dB in a whole-message layout, whose stripe lasts 82 s, against 2.34 dB in the present groups, whose stripe lasts 9 s, and 2.04 dB unstriped. Under each of the four gates calculated for such tones a striped word needs more margin than an unstriped one: 0.2 to 1.8 dB more in the present groups and 0.2 to 1.1 dB more in the whole-message layout. Between the two striped layouts the difference goes either way, by up to 0.8 dB. With 1,280 tones of 16 ms the three are within 0.2 dB of one another `[derived]` ([CALC §2][calc-2], Table E; section 4). So for a word of few long tones a wider layout buys tolerance of a loss as long as a word or a group and pays for it under repeated fades. These are tone counts at the worst phase, not decoding probabilities.
3. The price of a pseudo-random order rises with the margin in use. With 96 or 128 tones per word a 10 dB or 13 dB loss scattered at the tone scale leaves some word with two tones or fewer, at the levels the sources computed: for 128 tones and 130 words, at the level exceeded with 99 % probability (IC); for 96 tones and 4 or 64 words, with probability above 10⁻³ (CALC) (section 5). With 1,280 tones the same loss costs 1.6 to 2.8 dB. The tones that are left must also tell the words apart, whatever the layout across words. With five-bit labels and 95 % of a word lost, a word of 96 tones keeps five, with a separation loss of 2.2 dB at the median and 4.0 dB in one case in ten, and is ambiguous in 4.3 × 10⁻⁴ of draws. A word of 128 tones gives 3.0 dB at the median and is ambiguous in 7 × 10⁻⁵ of draws. A word of 32 tones is ambiguous in 69 % of draws `[derived]` ([CALC §5.2][calc-52], [§5.3][calc-53]). Those are geometry for random draws of the label equations with a uniformly random surviving subset, not failure rates. How nearly a margin converts into tolerance therefore depends on the word's tone count as well as on the layout.
4. A layout that needs the message length is exposed when the start or the end is itself lost in the interruption ([IC §11][ic-s11], item 5).
5. With a whole-message layout a loss beyond the margin leaves nothing decodable, where word-serial order would have delivered the unaffected words ([IC §16][ic-s16], item 4). The DVB-SH guideline warns, for a stream of codewords each wanted on its own, that a long interleaver can make reception worse when the margin is under about 4 dB `[standard]` ([IC §6.5][ic-65]).

**For the computational ceiling.**

1. The expensive work, the spectral history, is shared by every layout. Its memory grows in proportion to the span: by the scaling of section 7.1, about 0.8 MiB per thousand rows with six windows for the 32-position bank, and 1.5 MiB for the 64-position bank (*derived here*: 1,000 × 6 × 136 bytes = 0.78 MiB; 1,000 × 6 × 264 bytes = 1.51 MiB). This is one term of the workspace.
2. What multiplies with the number of layouts is the blind search around the gather: cursors, address banks, clock trials and the raised cutoff. The real receiver raises its cutoff with the number of trials, so RC concludes that more widths cost sensitivity as well as work; it gives no figure. Separately, the validation record documents a cost of wider striping, one preset rising from 28 to 30 copies, and RC does not say which mechanism caused it (section 6). The generic model, which is not the modem's detector, puts 130 layouts at about 2 dB.
3. The clock search is tied to the span. The present grid is at its maximum of 11 trials at the widest present span, 1,024 s, with an 8 ms hop and 100 parts per million. At a 16 or 32 ms hop the same span takes 7 or 5 trials (*derived here*, section 7.3).
4. After the tone energies, no construction is expensive for one layout at these sizes, by IC's count of operations. A fixed permutation is a gather, and in IC's matrix form a change of layout only permutes columns. That form counts operations and assumes nothing about the modem's implementation, and nothing was measured, so whether it suits matrix-product hardware is not shown (section 7.3). Layouts differ in how many hypotheses they force, not in the counted cost of one.
5. Whole-message layouts delay every decision to the end of the message, and the present structure already listens seven to nine word periods after the data at width seven.
6. None of this can be turned into a statement about the ceiling of the present receiver, because no measurement of its multi-width throughput was found in the parts of the repository that RC read (section 6).

RC's own conclusion stands: any wider spreading has a receiver price already visible at seven words, and the evidence does not show which construction pays that price best ([RC §6][rc-6]). IC adds that better constructions than any listed may exist ([IC §11][ic-s11]).

## 11. What this note does not establish

**From the constructions review** ([IC §13][ic-s13]).

- No decoding probability. Every shortfall figure counts surviving symbols; none models noise, noncoherent combining, tracking or the modem's decoder.
- No statement that periodic gating at the resonant periods found occurs on any real path, nor how often.
- The gate search is a finite sample of periods, phases, two off shares, two message sizes and two seeds. Absence of a total loss in the sample is not proof of absence.
- The idealised "stripes within groups of at most 7" is not the modem's exact stripe permutation or group-splitting rule.
- Whether the modem's word code, with a given layout, achieves the block-fading diversity that the bound of section 3.4 allows.
- Memory in bytes for the spectral history: IC had no row size. Section 7.1 scales RC's, for one term only.
- Anything about the width of soft values in DVB-SH beyond the derived 4.86 bits per code bit.
- Fountain, rateless or sliding-window erasure codes across words, which need no length and may suit a stream. They were outside the items searched.
- **Figures given from memory and not verified:** that `1/√5` is the best constant any fixed rotation can guarantee (Hurwitz); that the best constants for arbitrary nested sequences are `1/ln 4 ≈ 0.72` for the smallest gap and `1/ln 2 ≈ 1.44` for the largest (de Bruijn and Erdős 1949); the order `N^(1/4)` of section 4; and the transform decoding idea attributed to Be'ery and Snyders 1986. If the second is right, placements somewhat better than golden ratio and bit reversal exist for the nested case ([IC §5.4][ic-54]).
- **Formulas read through tool summaries**, notably Mansour's, should be checked against the originals before use ([IC §16][ic-s16], item 10).
- **Sources named but not opened** ([IC §15][ic-s15]), so that statements about them are second-hand or absent: Ramsey, "Realization of optimum interleavers", 1970 (the technical report was read); Forney 1971; Divsalar and Pollara 1995; Crozier 2000; Crozier and Guinand 2001; Crozier, Lodge, Guinand and Hunt 1999 (their patent was read); Dinoi and Benedetto 2005; Daneshgaran and Laddomada; Sun and Takeshita 2005; Berrou and others 2004; 3GPP2 C.S0084; Knopp and Humblet 1997 and 2000; Boutros, Guillén i Fàbregas and Calvanese Strinati 2005 under the title in the scope; Boutros, Guillén i Fàbregas, Biglieri and Zémor (arXiv 0710.1182); Massey 1972; Nielsen 1973; Robertson 1992 and 1995; Sun and Valenti; Imad, Sicot and Houcke 2009; Sicot, Houcke and Barbier 2009; Burel and Gautier 2003; Lu, Li and Guan 2009; Gan and others 2013; Swaminathan and Madhukumar; Koetter and Vardy 2003; Forney 1966 (generalised minimum distance decoding); Fossorier and Lin 1995; Be'ery and Snyders 1986; Blömer and others 1995; Plank; the DVB-T2 and DVB-NGH specifications; Boutillon and Gnaedig; Dolinar and Divsalar; Hurwitz 1891; de Bruijn and Erdős 1949; Schmidt 1972; Roth 1964; Matoušek and Spencer 1996.
- **Searches not run** ([IC §14][ic-s14]): resonance between regular interleavers and periodic fading; tail-biting or cyclic convolutional interleavers; Dinoi and Benedetto, Daneshgaran and Laddomada, and Sun and Valenti individually; Fossorier and Lin; Forney's generalised minimum distance decoding; Be'ery and Snyders; Blömer and others and Plank; DVB-T2 and DVB-NGH time-interleaver memory; the 3GPP2 Ultra Mobile Broadband specification; the LTE interleaver length table; de Bruijn and Erdős, Hurwitz, Roth, Matoušek and Spencer, Schmidt; two-dimensional low-discrepancy constructions; streaming or sliding-window erasure codes.

**From the repository review** ([RC §8][rc-8]).

- Any reception probability. Every derived figure is a count of tones or a planning formula.
- That the present layout works on the air. It has never been transmitted; the evidence for it is synthetic, mostly with a known opening.
- That striping would have rescued the 24 December message. The recording cannot test a layout that was not sent.
- The receiver's behaviour when it joins a striped group late. Not found in any test read.
- The current cost of the seven-width receiver. The figures of section 6 are row counts and trial counts, not timings.
- The waveforms that automatic planning selects today for each relay and word count. The planner was not run.
- Fade statistics, and anything about the detectors below 9 kHz or for long holds under interruption beyond the cited planning rules.
- That the line numbers hold beyond commit `9896a34f`.
- **Read in part only** ([RC §9][rc-9]): the receiver source (6,269 lines), the modem, planner, coded-MFSK, workspace and tone-observation sources, the modem guide, the validation record, the satellite guide and the specification. The row and megabyte figures cover one term of the workspace formula; the scoring workspace and address banks are additional. Paths not read may treat late joins, quiet slots or missing lanes differently ([RC §11][rc-11], items 12 and 15).
- **Not opened at all** ([RC §9][rc-9]): the replay and simulation tests and sources, the audio source, the graphical interface sources other than the cited parts, several earlier research notes and appraisals, the remaining field notes, the audio recordings, and the sources of this pass's calculations. RC lists them by path.
- **External sources the repository cites, none opened** ([RC §10][rc-10]): the AMSAT pages for RS-44 and TO-108 and two operator accounts; streaming-code papers (Fong and others; Kas Hanna and others; Huang and others; Liva, Paolini and Chiani); Divsalar and Pollara, Ramsey, Forney, Viterbi, Baum and Pursley; block-fading and finite-length papers (Boutros and others; Wiesmayr and others; Polyanskiy, Poor and Verdú; Yang, Durisi and Polyanskiy; Gómez-Vilardebó and others); ITU-R P.681-11 and P.372; Vogel and Goldhirsh; Pu and others; and the reviews of the previous satellite pass.

**From the calculations** ([CALC][calc-not]).

- The real receiver. Its scorer normalises and clips, searches timing, frequency, drift and several layouts, and decides quiet. The energy rule is exact for plain energy summation only.
- Acquisition from a fragment, and what that search costs.
- The end of a message: a loss at the end looks like quiet.
- The actual codebook. In CALC sections 1 to 4 a random codebook stands in for the keyed 32-label code. Words of the real code can agree in some labels, which matters when few tones survive. CALC section 5 models the label equations of the compact coded MFSK form, drawn at random, and gives geometry only. With five-bit labels and 95 % lost, a word of 96 tones keeps five, with a separation loss of 2.2 dB at the median and 4.0 dB in one case in ten, and is ambiguous in 4.3 × 10⁻⁴ of draws; a word of 128 tones gives 3.0 dB at the median and 7 × 10⁻⁵; a word of 32 tones is ambiguous in 69 % of draws `[derived]` ([CALC §5][calc-5]). None of these is a failure rate. The long-hold, hopped and sub-9 kHz forms build their labels differently and are not modelled ([CALC §5.4][calc-54]).
- That a layout of whole tones reaches the limit of CALC section 3. That calculation spreads a word perfectly evenly in continuous time, so its even spreading equals the limit by construction. CALC section 2 gives the deficits of layouts of whole tones: small for one contiguous loss, larger for few-tone words under repeated fades ([CALC §3][calc-3]; section 4).
- A wire format. The whole-message layout and the outer code are models.
- Real obstruction statistics.
- Receiver computation and memory, which CALC does not calculate.

**In this note.** RC was used for its sections 2 and 7 and its closing sections; its sections 3 to 5, on margin budgeting, field evidence and earlier research, are the subject of other notes. The arithmetic marked *derived here* is not part of any script of this pass.

## 12. Open questions

1. What does the complete multi-width receiver cost today, at its widest history, on the reference processors and graphics processors? No measurement was found in the parts of the repository that RC read; the modem guide and the validation record were read in part only (section 6; [RC §9][rc-9]).
2. Does the receiver recover a striped group whose opening precedes its capture, and can the keyed address of a word tell a late joiner where it is? Neither review examined the second ([IC §8.4][ic-84]; [RC §8][rc-8]).
3. Do gates at the resonant periods of regular layouts occur on real paths? The plainest example is a period of two symbol slots ([IC §11][ic-s11], item 3). This is a question for the propagation notes.
4. Does the modem's hashed rotation behave like the pseudo-random order IC tested? It is a cyclic rotation of lanes chosen by a public hash, not a keyed shuffle, and it has been tried against seven gates only ([CALC §2][calc-2]).
5. How do the clock-slope search and the admission cutoff behave for a span several times the present maximum? Section 7.3 shows only that the present grid is at its limit of 11 trials for the widest present span at an 8 ms hop and 100 parts per million, and that what the rule does beyond 15 hops was not read.
6. What is the literature on tail-wrapped stream layouts, whose interior does not depend on the length ([IC §3.8][ic-38])? No search was run.
7. Do nested placements closer to the constants recalled in section 11 exist in usable form, and are there layouts balanced in time and in gate phase at once ([IC §11][ic-s11], item 6)?
8. Can a layout's parameters be recognised from the code's own structure at symbol energies below the noise ([IC §8.2][ic-82])?
9. How much would soft-input decoding of an outer code gain for this word code ([IC §9.4][ic-94])? Coding across words changes what the interleaver has to guarantee, and belongs to the coding note.
10. How does a layout that spreads a word's tones beyond its own slot interact with closing a message on scored quiet? An earlier review recommended that a block's looks stay inside its own slot; the implementation does otherwise, and RC found no document recording that the recommendation was weighed and set aside ([RC §11][rc-11], item 8).
11. Does a fade that is a blob in time and frequency, as on a hopping profile, call for two-dimensional constructions? [Blaum, Bruck and Vardy][src-blaum] (abstract only) treat clusters in two and three dimensions; in one dimension their result reduces to the round robin. IC did not pursue it ([IC §6.1][ic-61]).
12. Do acquisition trains ahead of the payload shift the group boundaries on the air ([RC §2.4][rc-24])? How often trains are sent was not examined.
13. How does a label select a tone position? This note first asked how an eight-bit label could select one of 32 or 64 positions, which neither review says. The question is settled, by a coordinator's note added after this note was written: on the compact coded MFSK waveforms a label has as many bits as a tone has positions, five at 32 positions and six at 64. Eight bits belong to the standard waveform, and below 9 kHz a label has ten bits reduced to five positions (`src/matrix/modem.cpp`, `label_bits`, commit `9896a34f`; [synthesis brief, correction 6][synth]; modelled in [CALC §5.1][calc-51]). What stays open is the arithmetic that IC built on 256 positions. Its stored-energy memory is rescaled in section 7.1. Its copy-combining and transform counts were not redone by IC for 32 or 64 positions, and section 7.3 gives this note's own figures for them (section 13, row 1).

## 13. Contradictions and doubts

**Found between IC, RC, CALC and the research brief while writing this note.** Rows 15 to 20 were added in correcting it against an independent audit.

| # | Subject | The two sides | Status |
|---:|---|---|---|
| 1 | Positions per tone | IC took the brief's eight-bit labels to mean 256 positions per tone ([IC §9.1][ic-91], [§7.5][ic-75]). RC's history rows hold a 32- or a 64-position bank; other profiles have 16 or 5 positions ([RC §2.3][rc-23], [§2.6][rc-26], script section 5) | A real difference, settled by correction 6 of the [synthesis brief][synth], which was added after this note was first written: a label has eight bits only on the standard waveform, five at 32 positions and six at 64 on compact coded MFSK, and ten bits reduced to five positions below 9 kHz. IC's stored-energy memory and matrix width are 8 or 4 times too large for those banks, and its copy-combining and transform counts assume 256; with 32 or 64 positions the transform comparison may reverse (section 7.3). Its count for direct scoring does not depend on it |
| 2 | Bytes per history row | IC: not available ([IC §7.5][ic-75], [§13][ic-s13]). RC: 136 or 264 bytes per row and window, stated in its [script output][rc-out], section 5; its section 2.8 gives the rows and megabytes ([RC §2.8][rc-28]) | RC fills the gap, for one workspace term |
| 3 | What the history budget is | IC treats 35,840 rows as the budget; the brief says 35,840 rows or 1,024 s. RC: 35,840 rows times the hop below ten looks, the smaller of 128,000 rows times the hop and 1,024 s from ten looks, and two further caps; the real history is 39,967 rows where the span is 35,840 | IC's multiples of 2.3, 4.6 and 18.6 hold for 20.48 s words at a 4 ms hop only, and for the span term only |
| 4 | "Stripes within groups" under a gate | IC's model is a plain round robin in groups of up to seven with the remainder in a short last group: 3.6 to 6.7 % of half-off gates erase a word, the worst at a period of two slots. CALC copies the real arithmetic, with rotation, lane permutations and balanced tail groups: no word lost in seven gates | Consistent once the model is named; IC says its model is idealised. Both lose whole groups to a loss as long as a group |
| 5 | How exact "exactly balanced" is | IC's summary gives 0.00 to 0.07 dB "at every message length" ([IC §1.4][ic-14], item 3). The sweep over lengths was run at a loss of half the airtime only. At 75, 90 and 95 % the one-symbol deficit is 0.14, 0.66 and 1.07 dB for 128 symbols (script F); CALC gives 0.19 and 0.79 dB at 75 and 90 % for 96 tones | IC's figures and CALC agree. IC's summary sentence is loosely worded |
| 6 | Shortfall under random placement | IC: 1.7 dB for 128 symbols and 130 words at half lost. CALC: 2.35 dB for 96 tones and 64 words | Consistent. Different layout model, word size and probability level; at the same level and sizes they agree to one tone (section 5) |
| 7 | Which layouts pay the statistical cost | IC's summary attaches it to a fully random layout and shows the one-per-stripe layout escaping it. That column is for one contiguous loss. IC's script note and CALC put the one-per-stripe layout at the binomial figure under scattered loss | Consistent, but the summary can be misread |
| 8 | Size of the shortfall under a gate | IC: worst 2.1 to 2.4 dB at half-off gates. CALC: 7.04 dB needed against a 3.01 dB average | Consistent once the counting is named. CALC counts every touched slot as lost and compares with the time average, so its 7.04 dB includes the 6.02 dB that an unbroken word also needs at that gate. The layouts' own share there is 1.02 to 1.76 dB, and it belongs beside IC's gates that are off three quarters of the time (median 0.6 to 0.9 dB, worst 3.6 to 4.6 dB), not beside the half-off ones. The second CALC gate, with 3.59 dB realised, is the one nearer IC's half-off gates (section 4) |
| 9 | Does losing half the energy cost 3 dB? | IC cites DVB-SH: a rate-1/3 turbo code with coherent detection pays 5.3 dB for half erased ([IC §6.5][ic-65]). CALC: an equal-weight sum of tone energies pays exactly the energy lost, on six conditions, the sixth being that the surviving tones still tell the words apart ([CALC §1.2][calc-12]) | Different code and detector. Neither is the real receiver |
| 10 | Layouts searched for the present structure | IC: "group widths are searched", "per group". RC: one cursor per width, up to seven | No conflict; RC is the more specific |
| 11 | Longest message | The brief and IC use 130 words; CALC up to 128. RC: text is at most 84 words, private attachments can exceed 90 ([RC §2.4][rc-24]) | The counts 130 and 8,515 become 84 and 3,570 for text |
| 12 | What a layout hypothesis costs | IC counts regrouping and rescoring and calls the spectral work shared. RC shows the present receiver also repeating clock trials, address banks, detector rows and a cutoff increase per width | A difference of scope. IC's count is a floor |
| 13 | Late entry | IC: the use of the keyed address was not examined. RC: each word has a keyed address; no test of a late join was found | Unresolved |
| 14 | The research brief | Six statements are imprecise or wrong. RC found five: order inside a word; the width limit; when the receivers joined on 26 December; spreading inside long holds; the default margin ([RC §11][rc-11], items 1 to 5). The sixth, the number of bits in a label, was added to the corrections later (row 1) | Corrected in the [synthesis brief][synth]; this note follows the six corrections |
| 15 | What a word of few surviving tones is worth | IC: at a 13 dB margin a word of 128 symbols is left with about 6, and one symbol more or less is 1 dB, a count of symbols ([IC §6.4][ic-64]). CALC: with five-bit labels those six tones have a separation loss of 3.0 dB at the median and are ambiguous in 7 × 10⁻⁵ of draws; five tones of a 96-tone word 2.2 dB at the median, 4.0 dB in one case in ten, and 4.3 × 10⁻⁴; two tones of a 32-tone word are ambiguous in 69 % ([CALC §5][calc-5]) | No conflict: IC counts symbols and says so. CALC adds a cost that the count leaves out, and it is geometry, not a failure rate. This note at first carried the count alone where note 80 carried both; sections 5, 10 and 11 now carry both |
| 16 | Does striping help under a gate? | IC: with no interleaving 34 to 39 % of sampled half-off gates erase a whole word; the one-per-stripe pseudo-random layout loses none ([IC §6.3][ic-63]). CALC Table E: for 96 tones of 1.28 s the unstriped word needs 0.2 to 1.8 dB less margin than either striped layout under each of four gates, and loses no word | Consistent. IC's sample includes periods up to the airtime, at which an off time swallows a whole word. CALC's four gates have periods of 5.12 to 60 s, all shorter than its 122.88 s word. Striping wins against a loss as long as a word. For a word of few long tones it costs margin against a gate that is short against the word. With 1,280 tones of 16 ms the layouts are within 0.2 dB (section 4) |
| 17 | Even spreading and the limit | CALC §3: spreading every word evenly over the message delivers exactly the limit set by the message's total energy, in every case computed ([CALC §3][calc-3]). CALC §2, Table E: a whole-message layout of 96 tones of 1.28 s needs 0.2 to 1.1 dB more than an unstriped word under four gates, and 3.10 dB where the average loss is 1.76 dB | No conflict, and CALC says so. The first is true by construction: that model spreads a word perfectly evenly in continuous time. The second counts whole tones in a layout. The limit says what the energy allows, not that a layout of whole tones reaches it |
| 18 | Whole-message against groups of seven under a gate | The whole-message layout needs 0.8 dB more than the groups at 40 s on, 20 s off with 64 words, 0.2 dB more at 7 s on, 3 s off with 64 words, 0.7 dB less at the 5.12 s period with 16 words, and the same at the 20.48 s period (CALC Table E) | Neither is uniformly the better under repeated fades of few long tones. The whole-message layout is the better for one contiguous loss longer than a group (section 3.2) |
| 19 | A loss shorter than a tone | The scales table of the synthesis brief: a loss shorter than a tone attenuates every tone alike. CALC §4.4 says that of a loss much shorter than a tone, in its model of loss scattered through the message. CALC §1.2, condition 1 and Table 5: a loss of part of one coherently integrated interval leaves the square of the share kept, 6.02 dB for half | The short wording holds for a repeated loss much shorter than a tone. A single partial loss of a coherent interval costs more than the energy it removes. Section 10 now gives both; note 80 reports the 6.02 dB case in its section 13 |
| 20 | Which throughput figures predate the seven-width receiver (inside RC) | RC's summary and its closing section: the published throughput tables predate the seven-width receiver ([RC §8][rc-8]). RC §2.8: the guide says that of the first table only; three results are from "earlier wire and receiver layouts", one of them at "the original seven-width 236.544 s aperture" in the earlier search; for the AO-7 B result no limit is stated | RC's summary is looser than its section. RC found no current measurement of the complete multi-width receiver at its widest history. For five of the six results the repository says itself that they come from earlier receivers, searches or layouts; for the sixth RC does not say which receiver it was (section 6) |

**Carried over from the constructions review** ([IC §16][ic-s16]).

| # | Subject | Content |
|---:|---|---|
| 1 | Memory saving of convolutional over block interleaving | One half, one quarter, or 0.46 to 0.47 by IC's count. The figures differ by how the block interleaver is counted |
| 2 | What bounds the spread of an S-random interleaver | `√(2N)`, `√(N/2) + 1` as what designs reach, or `√N`, in three sources that define spread differently |
| 3 | Golden interleavers and bursts | The patent aims to spread bursts of any length; Xie, Wang and Li warn of periodic error patterns; IC finds near-ideal balance for one burst and total loss at particular gate periods. Compatible once "burst" means one contiguous burst |
| 4 | Long interleaving can hurt | The DVB-SH guideline says so for margins under about 4 dB. The user's position is that incomplete interruption tolerance is never preferable. The guideline's case is a stream of codewords each wanted on its own. One consequence remains: with whole-message interleaving a loss beyond the margin leaves nothing decodable |
| 5 | Scope against sources | Robertson 1992 was found, not 1995. The author lists of the prunable S-random paper differ between sources. The Boutros paper obtained is the 2004 conference paper, not the 2005 one named |
| 6 | A presumption the source did not support | One query assumed the CCSDS optical interleaver has 47 rows. The standard fixes no values |
| 7 | The Mariner 9 decoder | An article calls its transform a fast Fourier transform. It is a Walsh-Hadamard transform. Terminology only |
| 8 | Positions per tone | IC's own doubt about its assumption of 256, borne out by row 1 above |
| 9 | Helical interleaver delay | The abstract and the tool summary of the body give different expressions. The helical row of section 8 is unverified |
| 10 | Tool summaries | Several sources were read as summaries. Formulas from them need checking against the originals |

**Carried over from the repository review** ([RC §11][rc-11], items 6 to 16; items 1 to 5 are row 14 above).

| # | Subject | Content |
|---:|---|---|
| 6 | The relay-interruption note | It states the TO-108 rule as two cycles per word and tabulates plans for the earlier wire order. The code now requires eight cycles. The note is not annotated |
| 7 | The specification | Its section on interleaver span does not describe cross-word striping, and its paragraph on a long message describes a mechanism that does not exist. RC's fuller statement is that no outer code, payload copy or cross-episode assembly exists in the message and tone-observation sources or in the parts of the receiver it read |
| 8 | Looks inside their own slot | An earlier review recommended it so that a quiet slot is really empty. The implementation spreads looks across slots and compensates with uncertain decisions and longer listening. RC found no document recording that the recommendation was weighed and set aside |
| 9 | The earlier interleaver's guarantees | The test header says the previous layout guaranteed 928 tones at width four through 20 s and 736 at width seven through 60 s; the present table gives 966 and 743. The width limits differed, so the comparison is not like for like |
| 10 | The planner's charge | Its comment says an isolated gap cannot erase more placements after spreading, yet it charges the single-word figure. For a striped message this over-charges a short gap and says nothing about a long one `[review inference]` |
| 11 | The 26 December build | That it used the rule of 25 December is inferred from "interleave 1" and that rule's arithmetic |
| 12 | Receiver behaviour | Described from parts of a 6,269-line file |
| 13 | Acquisition trains | Their effect on group boundaries was read from the transmit helper only |
| 14 | The FT4 level table | Reading it as fading on one station's own path rests on two stations and decoder estimates |
| 15 | Row and megabyte figures | They cover one term of the workspace formula |
| 16 | Re-checking | Some statements from the validation record, the satellite guide and the receiver source were read early and not all re-checked at the end |

[ic]: reviews/review-interleaver-constructions-and-receiver-computation.md
[ic-out]: reviews/scripts/review-interleaver-constructions-and-receiver-computation.out.txt
[ic-12]: reviews/review-interleaver-constructions-and-receiver-computation.md#12-terms-used-here
[ic-14]: reviews/review-interleaver-constructions-and-receiver-computation.md#14-the-findings-in-brief
[ic-21]: reviews/review-interleaver-constructions-and-receiver-computation.md#21-ramseys-separation-definition
[ic-22]: reviews/review-interleaver-constructions-and-receiver-computation.md#22-spread-in-the-turbo-code-literature
[ic-23]: reviews/review-interleaver-constructions-and-receiver-computation.md#23-why-this-is-the-wrong-measure-for-a-long-interruption
[ic-31]: reviews/review-interleaver-constructions-and-receiver-computation.md#31-ramsey-1970-four-realisations-and-their-optimality
[ic-32]: reviews/review-interleaver-constructions-and-receiver-computation.md#32-forney-1971-and-the-fielded-forms
[ic-33]: reviews/review-interleaver-constructions-and-receiver-computation.md#33-memory-and-delay-against-a-block-interleaver
[ic-34]: reviews/review-interleaver-constructions-and-receiver-computation.md#34-synchronisation
[ic-35]: reviews/review-interleaver-constructions-and-receiver-computation.md#35-starting-and-ending-a-finite-message-the-flush
[ic-36]: reviews/review-interleaver-constructions-and-receiver-computation.md#36-helical-interleavers
[ic-37]: reviews/review-interleaver-constructions-and-receiver-computation.md#37-what-a-fixed-span-does-and-does-not-do
[ic-38]: reviews/review-interleaver-constructions-and-receiver-computation.md#38-wrapping-the-tail-into-the-head
[ic-41]: reviews/review-interleaver-constructions-and-receiver-computation.md#41-pruned-bit-reversal-interleavers
[ic-42]: reviews/review-interleaver-constructions-and-receiver-computation.md#42-prunable-s-random-and-other-variable-size-turbo-interleavers
[ic-43]: reviews/review-interleaver-constructions-and-receiver-computation.md#43-permutation-polynomial-and-almost-regular-interleavers
[ic-44]: reviews/review-interleaver-constructions-and-receiver-computation.md#44-which-property-holds-for-every-prefix-or-every-length
[ic-51]: reviews/review-interleaver-constructions-and-receiver-computation.md#51-golden-ratio-placement-and-the-three-distance-theorem
[ic-52]: reviews/review-interleaver-constructions-and-receiver-computation.md#52-the-van-der-corput-sequence-bit-reversal
[ic-53]: reviews/review-interleaver-constructions-and-receiver-computation.md#53-discrepancy-of-one-words-positions
[ic-54]: reviews/review-interleaver-constructions-and-receiver-computation.md#54-best-achievable-separation-between-the-copies-of-one-symbol
[ic-61]: reviews/review-interleaver-constructions-and-receiver-computation.md#61-cluster-errors-in-more-than-one-dimension
[ic-62]: reviews/review-interleaver-constructions-and-receiver-computation.md#62-block-fading-the-singleton-bound-and-why-random-multiplexing-falls-short
[ic-63]: reviews/review-interleaver-constructions-and-receiver-computation.md#63-resonance-between-a-regular-layout-and-a-periodic-fade
[ic-64]: reviews/review-interleaver-constructions-and-receiver-computation.md#64-the-statistical-cost-of-a-fully-random-layout
[ic-65]: reviews/review-interleaver-constructions-and-receiver-computation.md#65-interleaving-as-averaging-and-what-an-erasure-costs-a-real-code
[ic-71]: reviews/review-interleaver-constructions-and-receiver-computation.md#71-dvb-sh-receiver-classes
[ic-72]: reviews/review-interleaver-constructions-and-receiver-computation.md#72-late-entry-the-uniform-late-profile
[ic-73]: reviews/review-interleaver-constructions-and-receiver-computation.md#73-the-ccsds-optical-convolutional-interleaver
[ic-75]: reviews/review-interleaver-constructions-and-receiver-computation.md#75-what-the-same-arithmetic-gives-for-this-modems-documented-budgets
[ic-81]: reviews/review-interleaver-constructions-and-receiver-computation.md#81-frame-synchronisation-with-a-known-pattern
[ic-82]: reviews/review-interleaver-constructions-and-receiver-computation.md#82-synchronisation-from-the-codes-own-structure
[ic-83]: reviews/review-interleaver-constructions-and-receiver-computation.md#83-blind-recognition-of-interleaver-parameters
[ic-84]: reviews/review-interleaver-constructions-and-receiver-computation.md#84-how-many-layouts-a-blind-receiver-must-be-able-to-form
[ic-85]: reviews/review-interleaver-constructions-and-receiver-computation.md#85-synchronisation-patterns-distributed-through-the-frame
[ic-91]: reviews/review-interleaver-constructions-and-receiver-computation.md#91-deinterleaving-as-a-gather-and-the-matrix-form-of-word-scoring
[ic-92]: reviews/review-interleaver-constructions-and-receiver-computation.md#92-transform-decoding-of-short-linear-codes
[ic-93]: reviews/review-interleaver-constructions-and-receiver-computation.md#93-erasure-decoding-of-an-outer-reed-solomon-code
[ic-94]: reviews/review-interleaver-constructions-and-receiver-computation.md#94-soft-input-decoding-of-the-outer-code
[ic-s10]: reviews/review-interleaver-constructions-and-receiver-computation.md#10-summary-by-construction
[ic-s11]: reviews/review-interleaver-constructions-and-receiver-computation.md#11-what-the-evidence-favours-and-what-it-rules-out-review-inference
[ic-s13]: reviews/review-interleaver-constructions-and-receiver-computation.md#13-what-this-review-does-not-establish
[ic-s14]: reviews/review-interleaver-constructions-and-receiver-computation.md#14-searches-not-run
[ic-s15]: reviews/review-interleaver-constructions-and-receiver-computation.md#15-sources-named-but-not-opened
[ic-s16]: reviews/review-interleaver-constructions-and-receiver-computation.md#16-contradictions-and-doubts
[rc]: reviews/review-repository-interleaving-and-field-evidence.md
[rc-out]: reviews/scripts/review-repository-interleaving-and-field-evidence.out.txt
[rc-22]: reviews/review-repository-interleaving-and-field-evidence.md#22-how-tones-are-ordered-inside-one-word
[rc-23]: reviews/review-repository-interleaving-and-field-evidence.md#23-the-width-rule
[rc-24]: reviews/review-repository-interleaving-and-field-evidence.md#24-how-a-message-is-cut-into-groups
[rc-25]: reviews/review-repository-interleaving-and-field-evidence.md#25-where-each-tone-goes-inside-a-group
[rc-26]: reviews/review-repository-interleaving-and-field-evidence.md#26-worked-examples
[rc-27]: reviews/review-repository-interleaving-and-field-evidence.md#27-what-a-contiguous-loss-removes
[rc-28]: reviews/review-repository-interleaving-and-field-evidence.md#28-what-the-receiver-searches-and-what-it-costs
[rc-29]: reviews/review-repository-interleaving-and-field-evidence.md#29-no-code-across-words
[rc-6]: reviews/review-repository-interleaving-and-field-evidence.md#6-every-situation-in-which-the-present-structure-gives-less-than-whole-message-interruption-tolerance
[rc-7]: reviews/review-repository-interleaving-and-field-evidence.md#7-constants-a-later-calculation-needs-to-reproduce-the-present-layout
[rc-8]: reviews/review-repository-interleaving-and-field-evidence.md#8-what-this-review-does-not-establish
[rc-9]: reviews/review-repository-interleaving-and-field-evidence.md#9-files-not-read
[rc-10]: reviews/review-repository-interleaving-and-field-evidence.md#10-sources-named-but-not-opened
[rc-11]: reviews/review-repository-interleaving-and-field-evidence.md#11-contradictions-and-doubts
[calc]: calc/README.md
[calc-1]: calc/README.md#1-the-energy-rule-for-one-word
[calc-2]: calc/README.md#2-retained-energy-of-the-worst-word-by-layout
[calc-12]: calc/README.md#12-conditions
[calc-3]: calc/README.md#3-delivery-through-random-obstruction
[calc-41]: calc/README.md#41-model-and-bound
[calc-42]: calc/README.md#42-results
[calc-43]: calc/README.md#43-a-few-parity-words-across-the-message
[calc-44]: calc/README.md#44-what-follows-and-what-does-not
[calc-5]: calc/README.md#5-how-many-labels-must-survive
[calc-51]: calc/README.md#51-model
[calc-52]: calc/README.md#52-results
[calc-53]: calc/README.md#53-what-follows
[calc-54]: calc/README.md#54-limits
[calc-not]: calc/README.md#what-these-calculations-do-not-establish
[calc-layout]: calc/layout_retained_energy.out.txt
[calc-scatter]: calc/scattered_loss_shortfall.out.txt
[calc-labels]: calc/surviving_label_distance.out.txt
[brief]: reviews/research-brief.md
[synth]: reviews/synthesis-brief.md#corrections-to-the-research-brief
[src-ramsey]: https://ntrs.nasa.gov/api/citations/19710001795/downloads/19710001795.pdf
[src-takeshita-survey]: https://arxiv.org/abs/cs/0601048
[src-xie]: https://wordpress.lehigh.edu/tjl3/files/2019/05/Turbo2006_interleaver.pdf
[src-threegap]: https://en.wikipedia.org/wiki/Three-gap_theorem
[src-golden]: https://patents.google.com/patent/US6339834
[src-mansour]: https://arxiv.org/abs/1410.4954
[src-blaum]: https://authors.library.caltech.edu/26066
[src-boutros]: https://guillen.eng.cam.ac.uk/files/conferences/allerton2004.pdf
[src-dvbs]: https://www.etsi.org/deliver/etsi_en/300400_300499/300421/01.01.02_60/en_300421v010102p.pdf
[src-ccsds]: https://ccsds.org/Pubs/142x0b1.pdf
[src-mathworks]: https://www.mathworks.com/help/satcom/ug/ccsds-optical-high-photon-efficiency-telemetry-waveform-generation.html
[src-dvbsh]: https://etsi.org/deliver/etsi_TS/102500_102599/102584/01.01.01_60/ts_102584v010101p.pdf
[src-wiki-burst]: https://en.wikipedia.org/wiki/Burst_error-correcting_code
[src-us7024597]: https://patents.google.com/patent/US7024597
[src-helical]: https://patents.google.com/patent/US4559625
[src-wiki-disc]: https://en.wikipedia.org/wiki/Discrepancy_of_hypergraphs
[src-downey]: https://ntrs.nasa.gov/citations/20210026504
[src-lin]: https://arxiv.org/abs/1404.3458
[src-didier]: https://arxiv.org/abs/0901.1886
[src-kv]: https://patents.google.com/patent/US6634007
[src-chandar]: https://arxiv.org/abs/0708.2911
[src-imad]: https://www.eurasip.org/Proceedings/Eusipco/Eusipco2007/Papers/a4p-j07.pdf

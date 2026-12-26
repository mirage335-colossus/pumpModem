# The repository today: how Matrix Modem FSK interleaves, what bounds it, and what the field and replay records show

Evidence review for the research pass on interruption tolerance and interleaving of Matrix Modem FSK. This reviewer read the repository only. No web source was opened and nothing was built or run except the small arithmetic script named below. Read-only `git log` and `git show` were used to read the history of one header.

**State read.** Branch `main`, commit `9896a34f`, on 26 December 2026. The working tree was clean apart from this research directory. Paths are relative to the repository root. `L310–326` means lines 310 to 326 of the named file at that commit.

**Labels.** `[code]` is source text, with file and line. `[documentation]` is repository prose (guides, specification, research notes); where that prose itself reports an operator's account, this is said. `[measured]` is a recorded on-air result or a replay of a recording, and the text says which. `[simulated]` is a synthetic test or simulation reported by the repository. `[derived]` is arithmetic done for this review from the cited code or records, reproduced by the script. `[review inference]` is this reviewer's reading and can be wrong.

**Script.** `reviews/scripts/review-repository-interleaving-and-field-evidence.py` re-implements the public layout arithmetic from the source and prints every `[derived]` figure below. Its output is `reviews/scripts/review-repository-interleaving-and-field-evidence.out.txt`. It first reproduces the repository's own survival table (section 2.7) for every word of every message length from 1 to 28, and it agrees with Tables A, C and D of this pass's `calc/layout_retained_energy.out.txt` where they overlap.

**Words used here.** *Width* is the number of adjacent words whose tones are striped together (the code calls it depth). A *group* is one such set of words. A *lane* is one word's place in its group. A *stripe* is a run of `width` consecutive tone slots that holds one tone of each lane. *Span* is the time from the first to the last tone of a group, which equals width times the word duration.

## 1. Findings in brief

1. **The present code stripes tones across at most seven adjacent words, and only for fixed-frequency coded MFSK.** The width is the smallest of a lane cap, a cap on rounds per group and a history budget divided by the word length (`include/datapump/matrix/modem.hpp` L310–326) `[code]`. Frequency hopping, every waveform that is not coded MFSK (long holds, the sub-9 kHz profile, the experimental two-tone hopping profile) and every single-word message get width one.
2. **A word's tones are never spread beyond its own group, so tolerance is set by the group span, not by the message.** For messages of up to seven words in a seven-wide profile the group is the message. Above that, the group is at most half the message at 8 to 14 words, a quarter at 28 and about a twelfth at 84 (section 2.4) `[derived]`.
3. **Long words lose the striping altogether.** A coded word longer than half the history budget has width one: above 71.68 s with 16 ms one-look tones, above 143.36 s with two or four looks at 62.5 Hz spacing, and above about 512 s with ten or more looks (section 2.3) `[derived]`.
4. **There is no code across words and no index, length or start marker.** Each ten-bit word is decoded alone and the text decoder accepts whatever contiguous run of words it is given (`src/matrix/message.cpp`; `src/matrix/tone_observation.hpp` L164–207) `[code]`. A lost word is a hole that nothing fills. A lost leading word gives well-formed wrong text.
5. **Neither on-air RS-44 Matrix transmission used the present layout.** On 24 December 2026 the seven 20.48 s words were contiguous. On 26 December the four 122.88 s words were sent with "interleave 1" under the rule of the previous day, which capped history at 240 s. The present rule, committed after that pass, would put those four words in one group spanning all 491.52 s (section 2.6) `[measured]`, `[code]`, `[derived]`.
6. **Both on-air failures are failures of the structure, in the sense that the energy that arrived was not shared between words.** On 24 December words 4 and 5 arrived 13 dB and 8 dB below unity while words 1 to 3 arrived near unity; the receiver closed after word 3 and rendered `AB`. On 26 December one site lacked the first 48.7 s and rendered `bdpi` after a normal completion (section 4) `[measured]`.
7. **Margin is budgeted per word against one fixed design gap per relay, not against a fraction of the message.** Reserve is block E/N0 available minus required. Interruption is charged as a retained fraction `f` of one word's tones. The only rule that turns a margin into an outage fraction grants one third of the linear surplus, `(1 − 10^(−M/10))/3`, and it is used for the sub-9 kHz two-round plan and for test suites (section 3) `[code]`.
8. **The receiver pays for every width it must consider.** One cursor and one address bank per width, clock-slope trials summed over all widths, a spectral history as long as the widest group, a raised admission cutoff, and up to nine word periods of listening after the last DATA word before a satellite message can be closed (section 2.8) `[code]`, `[derived]`. The published throughput tables predate the seven-width receiver `[documentation]`.
9. **The specification asks for more than is built.** It requires spreading "copies of the entire payload or outer-code redundancy across the configured interval" for a message of several words, and recovery from every allowed capture window (`_appraisal/matrixModem-FSK.md` L159–163, L126–132) `[documentation]`. None of that exists in the source read.

## 2. The interleaving structure as implemented and specified

### 2.1 Three different things are called interleaving

The repository uses the word for three mechanisms, and only the first two bear on interruption of a short-word message.

- **Order of the 32L tone slots inside one word.** Set when the word's schedule is built (`src/matrix/modem.cpp` L880–896) `[code]`.
- **Cross-word tone striping for coded MFSK.** A permutation of the already scheduled tones of up to seven adjacent words (`include/datapump/matrix/modem.hpp` L303–367; `src/matrix/tone_observation.hpp` L95–105 and L164–207) `[code]`.
- **Rounds, or visits, inside one long-hold word.** A long tone hold is cut into equal visits one full round apart (`src/matrix/modem.cpp` L882–892; `src/matrix/link_plan.cpp` L1565–1596, L2369–2415, L2746–2760) `[code]`. This spreads one word over its own duration and never touches a neighbouring word.

The planner comment "Map the interleaved launch points onto the sampled calendar" (`src/matrix/modem.cpp` L730–741) concerns packed launch offsets inside hopping dwells and is not word interleaving `[code]`.

### 2.2 How tones are ordered inside one word

A word is 32 eight-bit labels, each a keyed set of XOR equations of the ten payload bits, sent `L` times, giving `32L` tone slots (`_appraisal/matrixModem-FSK.md` L94; `include/datapump/matrix/modem.hpp` L50–51 and L571) `[documentation]`, `[code]`.

For coded MFSK the order is a single keyed Fisher–Yates shuffle of all `32L` slots. The code fills `order[i] = i % 32` and shuffles the whole array with a keystream drawn from the key and the word's address (`src/matrix/modem.cpp` L893–896; the shuffle is L212–217) `[code]`. The specification's diagram says the same: "Repeat each label L times / Shuffle all 32L tone slots" (`_appraisal/matrixModem-FSK.md` L86) `[documentation]`. Coded MFSK cannot take the other branch, because validation forbids `hopping` and requires one cell per tone for it (`src/matrix/modem.cpp` L622–632; `include/datapump/matrix/modem.hpp` L742–745) `[code]`.

Two consequences follow. Copies of one label have no guaranteed separation and can be adjacent `[review inference]`. And for coded MFSK all copies share the same 32 label equations; fresh equations per round are drawn only for two-visit wide-offset words, two-visit sub-9 kHz words, subdivided rolling words and long non-wide-offset words with more than four copies (`src/matrix/modem.cpp` L917–922) `[code]`.

The round structure exists for other profiles. When the profile hops, or is the two-visit sub-9 kHz word, or is a long-hold word with more than one copy, the code shuffles one round of 32 and repeats it "so successive visits are one full round apart"; the hopping profile redraws the round for every copy (`src/matrix/modem.cpp` L882–892) `[code]`.

### 2.3 The width rule

```cpp
static constexpr unsigned mfsk_max_depth = 7;
static constexpr std::size_t mfsk_group_rows = 35'840;
constexpr unsigned mfsk_interleave_depth() const {
    if (!coded_mfsk || fhss.enabled() || !copies || !max_word_samples()) return 1;
    const auto hop = mfsk_projection_step();
    const auto budget = mfsk_looks < 10 ? mfsk_group_rows * hop :
        std::min<std::size_t>(128'000 * hop, 1024 * iq_rate());
    const auto lanes = mfsk_looks <= 2 ? std::clamp(copies, 4u, mfsk_max_depth) :
        mfsk_looks == 10 && copies >= 25 ? 4u : mfsk_max_depth;
    const auto by_visits = ((mfsk_looks < 10 ? 280u : 200u) * symbols) / tone_count();
    return unsigned(std::max<std::size_t>(1, std::min<std::size_t>(
        {lanes, by_visits, budget / max_word_samples()})));
}
```

(`include/datapump/matrix/modem.hpp` L308–326) `[code]`. Three public limits act, and the smallest wins.

- **Lane cap.** Seven, except that one- and two-look words get `clamp(copies, 4, 7)` and ten-look words with 25 or more copies get four. The comment gives the reason as blind starts per second for short words and "the UHF replay budget" for the ten-look case (L315–322) `[code]`.
- **Rounds per group.** `280/copies` below ten looks and `200/copies` otherwise, rounded down (L323) `[code]`. Width seven therefore needs at most 40 copies below ten looks and at most 28 above.
- **History budget.** Below ten looks, 35,840 search rows times the projection hop. At ten looks and above, the smaller of 128,000 rows times the hop and 1,024 s (L313–314) `[code]`. The hop is a quarter of the base look for one look, half for two to ten looks, and the whole base look above ten; the base look is 128 samples (16 ms), or 256 samples (32 ms) on the 31.25 Hz lattice (L295–302) `[code]`.

The comment states the intent: "Keep the dense blind search within seven 20.48 s words at a 4 ms hop... Allow up to four 256 s words at an 8 ms hop... Never choose wire order from local resources. RF hopping already distributes visits over the scheduled dwells" (L303–307) `[code]`. The guide repeats the rule and adds "A single long word always fits its own layout" (`docs/matrix-modem.md` L1962–1972) `[documentation]`.

The budget in seconds, and what it implies, by look count `[derived]`:

| Lattice, looks | Tone | History budget | Width 7 up to | Width 2 or more up to | Width 1 from |
|---|---:|---:|---|---|---|
| 62.5 Hz, 1 | 16 ms | 143.36 s | 40 copies, 20.48 s word | 140 copies, 71.68 s | 141 copies, 72.19 s |
| 62.5 Hz, 2 | 32 ms | 286.72 s | 40 copies, 40.96 s | 140 copies, 143.36 s | 141 copies, 144.38 s |
| 62.5 Hz, 4 | 64 ms | 286.72 s | 20 copies, 40.96 s | 70 copies, 143.36 s | 71 copies, 145.41 s |
| 62.5 Hz, 10 | 160 ms | 1,024 s | 24 copies, 122.88 s | 100 copies, 512 s | 101 copies, 517.12 s |
| 62.5 Hz, 40 | 640 ms | 1,024 s | 7 copies, 143.36 s | 25 copies, 512 s | 26 copies, 532.48 s |
| 31.25 Hz, 1 | 32 ms | 286.72 s | 40 copies, 40.96 s | 140 copies, 143.36 s | 141 copies, 144.38 s |
| 31.25 Hz, 40 | 1.28 s | 1,024 s | 3 copies, 122.88 s | 12 copies, 491.52 s | 13 copies, 532.48 s |
| 31.25 Hz, 160 | 5.12 s | 1,024 s | never | 3 copies, 491.52 s | 4 copies, 655.36 s |

The full table for every look count is in the script output, section 1b. The 16-position `wide_125` waveform uses the 128-sample base look and follows the 62.5 Hz rows `[code]` (L295–297).

**History of the rule** `[code]`, from `git show ed12cd33:include/datapump/matrix/modem.hpp`. On 25 December 2026 the rule was "Limit each group to four minutes of shared projection history": width was the smallest of seven, the copy count and `seconds × rate / word`, with `seconds` 144 for 16 ms tones and 240 otherwise, and one-copy words had width one. That rule gives width one for any word over 120 s. The present rule arrived in commit `d8e1cda5`, dated 26 December 14:35 −0600.

### 2.4 How a message is cut into groups

`mfsk_group(data_words, word)` fills groups of full width from the front. If the last group would be short, the last two groups are split as evenly as possible; with width two an odd count leaves a single word at the end (`include/datapump/matrix/modem.hpp` L327–340) `[code]`. The guide gives the examples 6 → 6, 8 → 4+4, 13 → 6+7 and 16 → 7+4+5 and states "At a maximum of two, an odd count necessarily leaves one singleton" (`docs/matrix-modem.md` L1974–1979) `[documentation]`. Only the sender knows the word count; "the receiver searches the permutations without knowing this count" (L329) `[code]`.

The script reproduces those splits and gives the share of the message that the widest group spans `[derived]`:

| Words | Width 7 profile (20.48 s words) | Widest group as share of message | Width 2 profile (49.15 s words, 96 copies) |
|---:|---|---:|---|
| 1 | 1 | 100 % | 1 (no striping) |
| 2 to 7 | one group | 100 % | 2; 2+1; 2+2; ... |
| 8 | 4+4 | 50 % | 2+2+2+2 |
| 13 | 6+7 | 54 % | six pairs and a single word |
| 16 | 7+4+5 | 44 % | eight pairs |
| 28 | 7+7+7+7 | 25 % | fourteen pairs |
| 84 | twelve groups of 7 | 8.3 % | 42 pairs, 2.4 % |

A text message is at most 64 bytes at no more than 13 bits per byte, so at most 84 words; private attachments can exceed 90 words (`include/datapump/matrix/message.hpp` L16 and L44–46; `src/gui/matrix/satellite_link.cpp` L264–265) `[code]`.

Two further cases remove striping from a group `[code]`. A group is not striped if any slot inside it is an explicit quiet transmit slot ("Never transpose through an explicit quiet slot", `src/matrix/tone_observation.hpp` L95–105). Group boundaries are computed over the whole transmitted sequence including such slots, so an acquisition train of preamble words and quiet slots ahead of the payload (`src/matrix/message.cpp`, `acquisition_train`) changes where the payload's groups fall. How often trains are sent was not examined `[review inference]`.

### 2.5 Where each tone goes inside a group

For lane `λ` of a group of width `w`, tone index `i` of that word (in the word's own keyed order):

```cpp
static constexpr unsigned mfsk_visit(unsigned depth, unsigned visit, unsigned lane = 0) {
    if (!lane && depth == mfsk_max_depth) return symbols - 1 - visit;
    const auto stride = lane ? 6 + (depth - 1) * (depth - 2) / 2 + lane : depth;
    return visit == symbols - 1 ? visit : stride * visit % (symbols - 1);
}
static constexpr unsigned mfsk_rotation(std::uint32_t stripe, unsigned depth) {
    auto x = (stripe + 1u) * 0x9e3779b9u;
    x = (x ^ (x >> 16)) * 0x85ebca6bu;
    return (x ^ (x >> 13)) % depth;
}
constexpr std::size_t mfsk_interleaved_tone(std::size_t lane, std::size_t tone, unsigned depth = 0) const {
    if (!depth) depth = mfsk_interleave_depth();
    if (depth == 1) return tone;
    const auto visit = unsigned(tone % symbols);
    const auto stripe = tone - visit + mfsk_visit(depth, visit, unsigned(lane));
    return stripe * depth + (lane + mfsk_rotation(std::uint32_t(stripe), depth)) % depth;
}
```

(`include/datapump/matrix/modem.hpp` L344–367) `[code]`. The physical slot is `stripe × w + (λ + rotation(stripe, w)) mod w`, where `stripe = 32⌊i/32⌋ + π(i mod 32)` and `π` is a fixed public permutation of 0..31 chosen by width and lane.

- The permutation is multiplication by a stride modulo 31 with position 31 fixed. Lane zero uses the stride equal to the width (2 to 6), except that lane zero at width seven reverses the order. The other lanes use strides 7 (width 2), 8–9 (width 3), 10–12, 13–16, 17–21 and 22–27 (width 7) `[code]`, `[derived]` (script section 6). The reason given is acquisition, not fading: with one shared order "a one-tone shift aligns most of that word to lane zero" in a blind search (L341–343) `[code]`. In a two-word test a common order "admitted 841 as the first word instead of 173"; with distinct permutations, across the 28 width and lane combinations "at most three of 32 corresponding visits coincide within a width, nine across different widths" (`docs/validation.md` L68–81) `[simulated]`.
- The rotation is a fixed 32-bit integer hash of the stripe number. Its stated purpose is "to avoid locking to a periodic relay gate" (L352–354) `[code]`.
- Each word keeps its own keyed address, mask, tone frequency and phase. The transmitter fills a placement table from each word's own schedule; nothing is added to or removed from the transmission (`src/matrix/tone_observation.hpp` L164–207; `docs/matrix-modem.md` L1981–1999) `[code]`, `[documentation]`.

What this guarantees `[derived]`: the map is a bijection for every width, and every stripe of `w` consecutive slots holds exactly one tone of each lane (script section 6). Each word's tones are therefore spread at even density over the whole group span. What it does not change: tone `i` stays inside its own block of 32 stripes, a window of `32 × w` tone durations (3.584 s for 16 ms tones at width seven; 163.84 s for 1.28 s tones at width four). Since the order inside a word is a keyed shuffle (2.2), which labels fall in which block is random per word.

### 2.6 Worked examples

**The 26 December 2026 RS-44 waveform.** Four words (`ab3pi`), 31.25 Hz spacing, 40 looks, three copies: 96 tones of 1.28 s, 122.88 s per word, DATA 491.52 s (`_ref/satellite/Astra-6.3/measurements/rs44-matrix-20261226/README.md` L42–53) `[measured]`. Under the present rule the hop is 32 ms, the budget is 1,024 s, the lane cap is 7, the round cap is 66 and the budget admits 8 words, so the width is 7 and a four-word message is one group spanning the whole 491.52 s `[derived]`. On the air it was not striped: the record says "Interleaving depth was one word" and every replay header reads "copies 3 interleave 1" (same README L53; `late-start.txt` line 1) `[measured]`. The rule of 25 December gives `240 s / 122.88 s = 1` for this word `[derived]`, and the present rule was committed about seven hours after the pass `[code]`; that the field build used the older rule is `[review inference]`.

**The 24 December 2026 RS-44 waveform.** Seven words (`AB3PI`), 62.5 Hz spacing, one look, 40 copies: 1,280 tones of 16 ms, 20.48 s per word, sent in contiguous order (`.../rs44-matrix-20261224/README.md`) `[measured]`. Under the present rule the hop is 4 ms, the budget is 143.36 s, and lanes, rounds and budget all give 7, so the seven words are one group spanning 143.36 s `[derived]`. This is the geometry the constant 35,840 was sized for (L303–304) `[code]`.

**A single word.** Width one always, because there is no neighbour (`modem.hpp` L332–333; `docs/matrix-modem.md` L1977–1978) `[code]`, `[documentation]`. Satellite Auto deliberately makes a one-word message long: it targets about half a typical pass of DATA (480 s for RS-44, 225 s for JO-97, 540 s for AO-7, 270 s for AO-73 and TO-108, 420 s for FO-29) and proposes word durations for 1, 2, 4, ... 128 words (`src/gui/matrix/satellite_link.cpp` L214–227 and L257–285; `docs/matrix-satellite.md` L457–496) `[code]`, `[documentation]`. Inside that one word the 32L slots are in one keyed shuffle.

**A frequency-hopping profile.** Width one: `fhss.enabled()` returns 1 at the first line of the rule, with the comment that RF hopping "already distributes visits over the scheduled dwells" `[code]`. Successive words and partial words can share one dwell, and "a single lost dwell can affect more than one word" (`_appraisal/matrixModem-FSK.md` L115–120) `[documentation]`. The diversity is in frequency; nothing spreads a word over more time than its own duration `[review inference]`.

**Long-hold HF profiles.** Not coded MFSK, so width one. One word can be cut into equal visits: Auto tries two or four visits of a one-visit hold when the estimated receiver work stays at or below 3.0 (`src/matrix/link_plan.cpp` L40–42, L60, L2746–2760), subdivides a wide-offset hold into up to ten visits (`max_rolling_visits = 10`, `modem.hpp` L78; `link_plan.cpp` L1565–1596), and allows up to 64 visits for ordinary rolling words (`modem.hpp` L81; `link_plan.cpp` L2369–2415) `[code]`. The guide's example is 16 visits of 512 s in a 262,144 s word (`docs/matrix-modem.md` L3152–3162) `[documentation]`. For `L` equal rounds "an outage of exactly one round removes the same fraction 1/L of each label's nominal exposure wherever that interval lies within DATA" (`_ref/algorithms-matrixModem/fsk-long-duration.md` L172–175) `[documentation]`. Words of hours each are not tied to one another in any way.

**Below 9 kHz.** Not coded MFSK, so width one. Five tone positions, 20 cells per tone, at most two copies (`modem.hpp` L43–48) `[code]`. With two copies the second round repeats the keyed order one full round later with fresh label equations (`modem.cpp` L827, L882–892, L917–922) `[code]`. The planner then plans "for a full third of the word" lost, or near the range limit for the fraction given by the one-third rule of section 3.4 (`link_plan.cpp` L1505–1512) `[code]`. With one copy there is no spreading at all.

### 2.7 What a contiguous loss removes

The repository's own geometric check counts whole tones left to the worst word after one blackout at the worst sample alignment, for 40 copies of 16 ms tones (1,280 tones per word), by the width of the group holding the word (`tests/matrix_interleave_survival.hpp` L22–33; `docs/matrix-modem.md` L2028–2041) `[code]`, `[documentation]`. The script reproduces every entry `[derived]`.

| Blackout | Width 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 5 s | 966 | 1,122 | 1,174 | 1,200 | 1,216 | 1,226 | 1,234 |
| 10 s | 654 | 966 | 1,070 | 1,122 | 1,154 | 1,174 | 1,189 |
| 20 s | 29 | 654 | 862 | 966 | 1,029 | 1,070 | 1,100 |
| 30 s | 0 | 341 | 654 | 810 | 904 | 966 | 1,011 |
| 60 s | 0 | 0 | 29 | 341 | 529 | 654 | 743 |

The test header records that "the previous round-chunk interleaver guaranteed 928 at depth four through 20 s and 736 at depth seven through 60 s" (L22–24) `[code]`. The guide states the limits of the table: "These are geometric bounds, not decoding probabilities" (L2033) `[documentation]`.

The same count for the 26 December geometry (96 tones of 1.28 s per word) `[derived]`:

| Blackout | Width 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 10 s | 87 | 91 | 92 | 93 | 93 | 93 | 93 |
| 60 s | 48 | 71 | 79 | 83 | 85 | 87 | 88 |
| 122.88 s (one word) | 0 | 47 | 63 | 71 | 75 | 79 | 81 |
| 245.76 s | 0 | 0 | 31 | 47 | 56 | 63 | 67 |
| 491.52 s | 0 | 0 | 0 | 0 | 18 | 31 | 40 |

In words `[derived]`: a loss of duration `D` inside a group of `w` words of duration `T` removes close to `D/(wT)` of every word in that group, to within a tone or two, and nothing from any other group. A loss of `wT` or longer that covers a group removes all of its words. A loss that straddles two groups is divided between them. With width one the loss falls on whichever words it covers, and a word is gone once the loss reaches its length.

For the four-word 26 December message under the present rule, and as it was sent `[derived]`:

| Loss | Tones kept per word, one four-word group | Worst word | Tones kept per word, as sent (width 1) |
|---|---|---:|---|
| First 48.736 s (the New Mexico start) | 86, 86, 86, 87 | 0.48 dB | 57, 96, 96, 96 |
| First word, 122.88 s | 72, 72, 72, 72 | 1.25 dB | 0, 96, 96, 96 |
| First half, 245.76 s | 48, 48, 48, 48 | 3.01 dB | 0, 0, 96, 96 |
| First three quarters | 24, 24, 24, 24 | 6.02 dB | 0, 0, 0, 96 |
| 60 s starting at 200 s | 84, 84, 84, 84 | 0.58 dB | 96, 60, 84, 96 |

The decibel column is `−10 log10` of the kept share, the energy the worst word lost. Whether the word then decodes is a separate matter of the detector, treated in section 3.2.

Seen from the whole message, the largest single loss, as a share of the message, for which every word keeps a share `10^(−M/10)` of its tones is `[derived]`, 96 tones per word, present group rule at width seven:

| Words | Groups | M = 3 dB | 6 dB | 10 dB | 13 dB |
|---:|---|---:|---:|---:|---:|
| 1, 2, 4, 7 | one group | 0.49–0.48 | 0.74–0.73 | 0.90–0.89 | 0.95–0.94 |
| 8 | 4+4 | 0.24 | 0.37 | 0.44 | 0.47 |
| 16 | 7+4+5 | 0.12 | 0.18 | 0.22 | 0.24 |
| 28 | 7+7+7+7 | 0.12 | 0.18 | 0.22 | 0.24 |
| 64 | ten groups (eight of 7, then 4+4) | 0.03 | 0.05 | 0.06 | 0.06 |
| 84 | twelve groups | 0.04 | 0.06 | 0.07 | 0.08 |
| ideal `1 − 10^(−M/10)` | | 0.50 | 0.75 | 0.90 | 0.95 |

Inside one group the present placement is within about 0.02 of the ideal share. Beyond one group the tolerated share is that of the shortest group: its share of the message times about 0.48 at 3 dB. One lost group already loses the message, which is why 64 words (shortest group four words) fare worse than 84 (all groups seven words).

### 2.8 What the receiver searches, and what it costs

The receiver is not told the layout. It keeps "one cursor per possible layout, with one shared FFT history" and iterates widths from the profile's maximum down to one (`src/matrix/receiver.cpp` L779–790, L5898–5909) `[code]`. The guide: "Each searched width has a separate onset cursor and address cache over the same FFT history" (`docs/matrix-modem.md` L2064–2065) `[documentation]`. The costs found:

- **Layout hypotheses and address banks.** One per width from 1 to the profile's width. The workspace budget charges `width + 1` code banks per address and detector rows for `tones × (width + 1)` (`src/matrix/workspace.cpp` L126–156) `[code]`.
- **Clock-slope trials.** For each width the grid is one trial up to half a projection step of slip across that width's span, then an odd grid of 3 to 11; a single-layout profile keeps the older menu of 1 or 9 (`modem.hpp` L392–411) `[code]`. The total `mfsk_search_count` is the sum over widths. `[derived]` examples at 0, 20 and 100 ppm: 40 copies of 16 ms tones, 7, 13 and 25 trials; 7 copies, 7, 7 and 11 (the guide's example, L2071–2073, agrees); the 26 December waveform at width seven, 7, 9 and 19; ten looks with 50 copies at width four, 4, 12 and 32.
- **Admission cutoff.** The cutoff is raised for the number of trials, `windows × mfsk_search_count` relative to a baseline (`src/matrix/receiver.cpp` L619–653) `[code]`. On satellite calendars the squared threshold also rises by `2 ln 7` for the seven public profiles (`docs/matrix-satellite.md` L507–513) `[documentation]`. More widths therefore cost sensitivity as well as work.
- **History.** `history_samples = span + 1024 × look + 4 × tone + span/2500`, with span = width × word, and `rows = history_samples / hop + 1`, each row holding one power per position and two statistics for each frequency window (`src/matrix/coded_mfsk.hpp` L433–436, L448–457) `[code]`. `[derived]`: 39,967 rows and about 31 MiB for six windows at 40 copies of 16 ms tones; 130,180 rows and about 101 MiB at ten looks with 50 copies; 28,075 rows and about 42 MiB for the 26 December waveform at width seven. Other workspace terms are not in these figures.
- **Planner work estimate.** `searches = starts × addresses × mfsk_search_count × windows`, multiplied by rows per word, plus a shared projection term (`src/matrix/link_plan.cpp` L604–615) `[code]`. Satellite calendars must each fit within work 1.0 on this hardware-independent scale and at most seven are kept (`satellite_link.cpp` L277, L290–303) `[code]`.
- **Listening after DATA.** A missing lane inside an admitted group is reported as uncertain and "cannot certify a physically quiet interval"; after a miss the receiver exhausts the widths that could follow before it counts quiet (`receiver.cpp` L5653–5682, L5869–5896, L5954–5966) `[code]`. The capture needed after the last DATA slot is `receive_quiet_span` word periods (`modem.hpp` L371–391) `[code]`: seven for one or two quiet slots and nine for five at width seven, which is 143.36 s and 184.32 s for 20.48 s words (`docs/matrix-modem.md` L2010–2014) `[documentation]`, and `[derived]` 1,105.92 s for the 26 December waveform at width seven, against 614.4 s at width one.
- **Loss of lock.** A physical input discontinuity resets the receiver's lock (`receiver.cpp` L6000–6034) `[code]`.

Throughput evidence `[documentation]`, for a Ryzen 5 PRO 5650U with 24 receiver workers unless stated.

- The table in `docs/matrix-modem.md` L2084–2100 gives 0.628 and 0.738 receiver seconds per input second for 40 copies at 62.5 Bd with six frequency windows, and 0.674 and 0.887 for 66 copies, but for "the earlier two-layout receiver". The guide says "These throughput numbers predate the seven-width receiver layout. They do not qualify the current search cost" (L2114–2115).
- A 66-copy, six-window stress case at "the original seven-width 236.544 s aperture" accumulated 4.95 s of backlog in 10.24 s (1.484 s/s); "This was the earlier search before the current public history bounds." A later run kept up at 0.772 s/s mean and 0.965 worst. On an EPYC 9355 with a Blackwell GPU the same geometry took 0.1511 s/s in Automatic. "These measurements are from earlier wire and receiver layouts. None qualify the current receiver's full multi-width search cost" (L2246–2272).
- A seven-calendar AO-7 B blind search averaged 0.583 s/s over five short intervals, range 0.477 to 0.716, with other jobs running (`docs/validation.md` L142–152).
- Wider striping raised the energy requirement in one preset: "Stronger interleaving has a cost. The 450 MHz, 40 W, 200 dB loss preset now uses 30 copies (153.6 s per word), up from 28", and one indoor-loss case "no longer qualifies" (`docs/validation.md` L88–96).

`[review inference]`: the 35,840-row budget appears to have been set so that the stress case above fits the laptop processor. Under the present rule 66 copies give width four and a 135.17 s span `[derived]`, where the stress case used 236.544 s. No current measurement of the complete multi-width receiver at its widest history was found.

### 2.9 No code across words

- The receiver scores each word alone: it sums each label's evidence over that word's tones and searches the 1,024 candidates (`src/matrix/coded_mfsk.hpp` L681–708) `[code]`.
- Striping is "a pure permutation": the guide says "A multiword group stripes its tone visits across lanes without changing its payload or adding symbols" and "There is no added length, lane identifier, header, padding, final symbol or automatic reply" (`docs/matrix-modem.md` L1989–1994) `[documentation]`.
- Text is a fixed dictionary bit stream packed into ten-bit words and padded; the decoder takes whatever contiguous words it receives, with no word index, checksum or start marker (`include/datapump/matrix/message.hpp`; `src/matrix/message.cpp`, read in full) `[code]`. "Changes to the filename or text, including truncation at a valid dictionary boundary, can go undetected" (`docs/matrix-modem.md` L7596–7598) `[documentation]`.
- A lost word stays lost. "It cannot recreate the four lost words" (`docs/matrix-modem.md` L2006–2007); "A brief fade can still erase DATA, so a resumed message with a missing word remains incomplete" (`docs/matrix-satellite.md` L553–554) `[documentation]`.
- The end of a message is inferred from scored quiet slots. "Two fully extinguished transmitted blocks can look exactly like physical quiet and cause premature closure" (`_appraisal/matrixModem-FSK.md` L483–502) `[documentation]`. Satellite use needs five quiet slots (`message.hpp`, `satellite_quiet_slots = 5`) `[code]`.

### 2.10 Specified but not implemented, and implemented but not specified

**Specified, not found in the source** `[documentation]` against `[code]`:

- "For a message of several words, distribute copies of the entire payload or outer-code redundancy across the configured interval. That assembly needs bounded state indexed by the configured schedule and the DATA-acquired alignment and ordinals so it can retain useful observations across physical reception episodes" (`_appraisal/matrixModem-FSK.md` L163). No outer code, payload copy or cross-episode assembly exists in `message.cpp`, `tone_observation.hpp` or the receiver parts read.
- "Spread the existing codeword across the full scheduled span... balance a keyed, aperiodic placement across the span in time" (L124). The cross-word placement is public and fixed, not keyed; only the order inside a word is keyed. The span is one group, not the scheduled span of the message.
- A declared loss target: "Configure a positive lost-hop fraction `f` and the longest bursts to survive... qualify at least `ceil(fH)` lost hops under the declared patterns", and for intermittent contacts "qualify recovery from every allowed window" (L129–130). No profile carries a declared lost fraction; the planner charges one design gap per word (section 3).
- "A random shuffle or an average lost fraction alone gives no recovery guarantee" and "Establish that each required surviving footprint distinguishes all words, by a bound or a count" (L132). The order inside a coded word is a random shuffle, and the only exact counts are for four 16-position two-copy schedules of an older geometry (section 5.1).
- "A receiver joining during a message may recover a complete suffix word... Report the recovered segment and any missing coverage" (L483–502). The 26 December replays rendered `bdpi` with no indication of missing coverage (section 4.1); whether the application layer reports it elsewhere was not examined.

**Implemented, described only in the guide or the source** `[code]`: the width rule and its three limits; the balanced split of the last two groups; the stride permutations and the rotation hash; the rule that a group containing an explicit quiet slot is not striped; the listening spans after a missed lane. The specification's "Interleaver span and lost hops" section does not mention cross-word striping at all `[documentation]`. The guide marks the change as a wire-order break: older receivers "cannot decode a new striped group" (`docs/matrix-modem.md` L1957–1960).

## 3. How margin and interruption are budgeted today

### 3.1 What margin and reserve mean

"Margin is available energy minus the model's requirement. It must cover the requested reserve" and "Keep fade reserve separate and count it once" (`Modem-Link-Planning.md` L79 and L53) `[documentation]`. In the coded MFSK planner the block energy ratio is `C/N0 + 10 log10(active seconds)`, the margin is that minus the required value, and a candidate is rejected when the margin is below `reserve_db` (`src/matrix/link_plan.cpp` L2250, L2264, L2291–2293) `[code]`. The reserve defaults to 3 dB in the planner input, may be 0 to 100 dB, and defaults to 13 dB in the satellite panel (`include/datapump/matrix/link_plan.hpp` L43; `link_plan.cpp` L71; `docs/matrix-satellite.md` L1308–1309) `[code]`, `[documentation]`. Satellite Auto selects the public word geometry at a fixed 55 dB-Hz reference with 13 dB reserve so that both ends choose alike, and the sender then enforces its own reserve on its two-leg budget (`satellite_link.cpp` L205–213; `docs/matrix-satellite.md` L497–499) `[code]`, `[documentation]`.

The reserve is a uniform level allowance. Nothing in the planner converts it into a tolerated loss of time `[review inference]` from the code cited in 3.2 to 3.5.

### 3.2 The retained-fraction charge

An interruption is described by four numbers: `gap_seconds`, `period_seconds`, `on_seconds` and `minimum_word_seconds` (`link_plan.hpp` L30–37) `[code]`. For one word of `active` seconds and tones of `tone` seconds:

```cpp
if (!(gap_seconds > 0.)) return 1.;
if (word < std::max(2. * gap_seconds, 8. * period_seconds)) return 0.;
double usable = word - gap_seconds - 2. * tone;
if (period_seconds > 0.) {
    const double cycles = std::floor(word / period_seconds);
    const double tail = word - cycles * period_seconds;
    const double worst = (cycles - 1.) * on_seconds + std::max(0., tail - (period_seconds - on_seconds));
    usable = std::min(usable, worst - 2. * (cycles + 1.) * tone);
}
return std::max(0., std::floor(usable / tone) * tone / word);
```

(`link_plan.cpp` L1703–1720) `[code]`. So one gap is charged per word, the word must be at least twice the gap or eight relay periods long, and two tones are discounted for partial overlap. The requirement with a retained fraction `f` of `N` tones is

`10 log10(required / (response × f)) − 5 log10(1 − K / (f N))`,

against `10 log10(required / response) − 5 log10(1 − K / N)` without loss, where `K` is the minimum number of tones the admission cutoff needs (`link_plan.cpp` L2235, L2253–2262) `[code]`. The comment gives the reason for the first term: "Lost rows still add noise. Retain the full look count and price saturation using only surviving placements." The research note states it as "Keep the full noise look count. The receiver has no erasure labels" (`_ref/satellite/Astra-6.3/relay-interruptions.md`, "Implemented planning rule") `[documentation]`. The charge is therefore `−10 log10 f` plus a small second term: 3.01 dB for half the tones, 6.02 dB for three quarters `[derived]`.

For a striped profile on a relay with a duty cycle the planner also takes the worst phase over every width and lane: `periodic_interleave_survival` sorts each lane's tone phases on the cycle, slides the lost span and subtracts a further allowance (`link_plan.cpp` L2045–2083, applied at L2307–2314) `[code]`. The plan then records `uninterrupted_margin_db` and `modeled_outage_fraction = 1 − f` (L2315–2318) `[code]`.

`[derived]` examples of `f` from the function above:

| Relay assumption | Word | Tone | Retained `f` | `−10 log10 f` |
|---|---:|---:|---:|---:|
| RS-44, one 10 s gap | 20.48 s | 16 ms | 0.510 | 2.92 dB |
| RS-44, one 10 s gap | 19.99 s | 16 ms | rejected (under twice the gap) | — |
| RS-44, one 10 s gap | 122.88 s | 1.28 s | 0.896 | 0.48 dB |
| RS-44, one 10 s gap | 491.52 s | 1.28 s | 0.974 | 0.11 dB |
| RS-44, one 20 s gap | 122.88 s | 1.28 s | 0.813 | 0.90 dB |
| AO-73, one 1 s gap | 3.072 s | 16 ms | 0.661 | 1.79 dB |
| TO-108, 2 s on in 7 s | 28.672 s | 32 ms | rejected (under eight periods) | — |
| TO-108, 2 s on in 7 s | 57.344 s | 32 ms | 0.234 | 6.31 dB |

The first row matches the 49.0 % lost tones tabulated in `relay-interruptions.md` for the earlier RS-44 plan `[documentation]`.

### 3.3 Which interruptions are assumed for each satellite

`matrix_interruption` returns no interruption for receive-only and geostationary targets or when the operator selects a zero gap; otherwise the gap is the operator's choice, or by default 10 s for RS-44 (NORAD 44909), 1 s for AO-73 (39444), and for others the relay's off time, with the relay's period and on time attached. The comment reads "Single-event engineering cases, not guaranteed fade durations" (`src/gui/matrix/satellite_link.cpp` L177–186) `[code]`. Only TO-108 has a cycle, 2 s on in 7 s (`include/datapump/satellite/health.hpp` L18–20) `[code]`.

| Relay | What Auto allows for | Source |
|---|---|---|
| TO-108 | At least eight modelled 7 s cycles per word, worst phase for every lane and width, and one further lost opening | `docs/matrix-satellite.md` L564, L577–581 `[documentation]` |
| RS-44 | "A single 10 s deep fade per word"; 20 s selectable; "Fades can exceed either allowance" | L565 `[documentation]` |
| AO-73 | "A single 1 s gap per word as a test assumption" | L566 `[documentation]` |
| JO-97, AO-7 A/B, FO-29 | No fixed gap | L567–568 `[documentation]` |
| Operator choices | 1, 5, 10, 20 s replace the single-fade assumption; Off is the uninterrupted baseline | L570–573 `[documentation]` |

The evidence behind these numbers is thin and the repository says so. RS-44: "about 20 dB fading for 10–20 s and sometimes about a minute" from one operator account of 2022, with no measured period or distribution; TO-108: roughly 2 s on and 5 s off from an operator and AMSAT report; AO-73: about 30 turns a minute in December 2023 (`relay-interruptions.md`, evidence table) `[documentation]` reporting operator accounts. "The available evidence supports rotational fading, but supplies no defensible universal period, depth, waveform, or deterministic calendar" (`_ref/satellite/Astra-6.3/health-rs44-qo100.md` L35–37) `[documentation]`.

The planner also stretches the message. With a pass target the word classes are `target / count` for count 1, 2, 4 ... 128, rounded to a public list of floors, and classes whose floor is below twice the gap are dropped (`satellite_link.cpp` L267–273) `[code]`. The stated reason: "One deep fade can erase a short message even if the interleaver spreads every word perfectly. Matrix Satellite therefore targets about half a typical pass in useful coded DATA. It increases repetitions within the waveform" (`docs/matrix-satellite.md` L459–462) `[documentation]`. With a duration constraint the planner starts at `max(2, minimum / round seconds)` copies, noting "Even a long message on a short pass needs interleaving", and among candidates within 10 % of the shortest airtime prefers one whose width is not one (`link_plan.cpp` L2085 onward, L2345–2363) `[code]`.

### 3.4 The one-third rule

`interruption_energy_limit(M) = (1 − 10^(−M/10)) / 3` (`link_plan.cpp` L1722–1725), described in the header as "At most one third of the linear energy surplus above the receiver target" (`link_plan.hpp` L188) `[code]`. It is used in two places. The sub-9 kHz planner with two copies plans for a third of the word lost, or near the range limit for this limit applied to the uninterrupted margin (`link_plan.cpp` L1505–1512) `[code]`. The simulation suites mute one contiguous run of 1 to `floor(limit × tones)` tones in each word, keeping energy before and after it (`src/gui/matrix/test_suite.hpp` L74–108) `[code]`.

| Margin `M` | Limit `(1 − 10^(−M/10))/3` | Energy share the margin could cover, `1 − 10^(−M/10)` |
|---:|---:|---:|
| 3 dB | 0.166 | 0.499 |
| 6 dB | 0.250 | 0.749 |
| 10 dB | 0.300 | 0.900 |
| 13 dB | 0.317 | 0.950 |
| 20 dB | 0.330 | 0.990 |

`[derived]`. The rule never grants more than a third of one word, at any margin.

### 3.5 Is operator margin tied to a guaranteed tolerated fraction of the message?

No rule of that kind was found `[review inference]` from the code read. The pieces that exist are: a per-word charge for one fixed gap chosen per relay (3.2, 3.3); a per-word one-third rule for the sub-9 kHz plan and the suites (3.4); a preference for striped profiles when airtime is nearly equal (3.3); and a stretch of the whole message toward half a pass (3.3). The planner works on one word and has no input for message length in its interruption charge; the group split is decided only at transmit time from the sender's local word count (`modem.hpp` L327–329) `[code]`. The guide states the consequence: "If an entire transmission or all evidence of its end is lost, interleaving cannot guarantee delivery" (`docs/matrix-modem.md` L2015–2016) `[documentation]`; and the link-planning note records a simulated case in which "One fade can erase a nominal margin" (`Modem-Link-Planning.md` L742) `[simulated]`.

## 4. Field and replay evidence about interruption

### 4.1 On-air transmissions

| Date (UTC), relay | Waveform and layout on the air | What was lost | What the receiver produced | Source |
|---|---|---|---|---|
| 23 Dec 2026, RS-44 | Three scheduled openings (3 copies × 4 looks at 15.625 Bd; 6 and 4 copies × 2 looks at 31.25 Bd) and a manual attempt (ten copies, seven words, 143.36 s) | Not known. "None of the three plans below has a confirmed transmission" | No DATA word in any replay of the Alamogordo recording | `_ref/satellite/Astra-6.3/rs44-matrix-launch.md` L3–15, L52–61; `measurements/rs44-matrix-20261223/README.md` `[measured]` |
| 23 Dec 2026, JO-97 | One copy, 62.5 Bd, seven words in a 4.1 s train including quiet | Not known. Transmission occurred; received level unknown | No DATA word at Fort Worth or Alamogordo. "No independent reception of AB3PI was established" | `jo97-matrix-launch.md` L17–26, L96–131 `[measured]` |
| 24 Dec 2026, RS-44 | `AB3PI`, seven 20.48 s words, 40 copies of 16 ms tones, contiguous order | Level per 20.48 s interval relative to unity: 0.796, 1.408, 0.894, 0.048, 0.148, 0.347, 0.011. That is about 61 s strong, 41 s deep loss, 20 s partial, 20 s deep loss | Alamogordo replay decoded words 1 to 3 and closed at word 4, rendering `AB`. Word 6 was recovered only by a separate restart. Words 4, 5 and 7 were not confirmed. Highland was negative | `measurements/rs44-matrix-20261224/README.md` `[measured]` |
| 26 Dec 2026, RS-44 | `ab3pi`, four 122.88 s words, three copies of 1.28 s tones, "interleave 1" | New Mexico and New York "joined during the first word", 48.736 s after its start. New Mexico's receiver changed band during the quiet interval | New Mexico: all four words, the first "from 57 complete placements", then three quiet observations and no completion. New York: words 2 to 4, normal completion, rendered `bdpi`. West Virginia: inconclusive | `measurements/rs44-matrix-20261226/README.md` L3–17, L70–78, L105–113 `[measured]` |

Two points on the 24 December record. The satellite was at about 81° elevation in Texas at word 4, and the note cites AMSAT's account of rotation fading but says the cause cannot be separated `[documentation]`. And the seven numbers are a recorded level series for 143 s of one pass at one site, the only one of its kind for Matrix in the repository `[review inference]`.

Three points on the 26 December record `[measured]`. First, no site decoded anything with the stock search: the predicted centre with a ±291.16 Hz search found no DATA at any site, and recovery needed frequency corrections of about +406 Hz in New Mexico and +1,615 Hz in New York, plus interference attenuation in New Mexico (README L105–113). Second, the first word was recovered in New Mexico only when the 52 s of unavailable lead-in was "represented with zero samples in memory"; the late-start control, which "omits only the 52 s lead-in", decoded words 2 to 4 from the same audio and rendered `bdpi` (README L168–183; `late-start.txt`). Third, "No single site provided both the four words and the entire quiet interval"; the complete result came from splicing New York audio into the quiet interval (README L3–8).

### 4.2 Other recorded evidence of level variation on RS-44

The repository holds one table that shows how unevenly a signal through RS-44 arrives. The Highland slot table lists WSJT-X signal reports for FT4 traffic in 77 consecutive 7.5 s slots on 23 December 2026 (`_ref/satellite/Astra-6.3/measurements/rs44-highland-20261223.csv`; `rs44-highland-reception.md` L20–31) `[measured]`. One station repeating the same call every 15 s was reported at −1, −12, no decode, −13, −7, −6, −9 and −3 dB from 14:24:07, while a second station through the same transponder stayed between −3 and 0 dB in the same two minutes. The first station dipped again to −14 and −12 dB at 14:26:22 and 14:26:37 while the second was at −2 and −5 dB, and then rose to +3 dB by 14:28:07. After about 14:28 both stations declined together, to −19 and −12 dB by 14:30, as the pass ended at the receiving site.

`[review inference]`: one station's signal fell by about 10 dB for 30 s or more, twice in three minutes, while another's did not, so those dips arose on that station's own path (its antenna, its uplink polarisation or the spacecraft's uplink pattern toward it), not in a common downlink fade. The values exist only for slots that decoded, they are decoder estimates in a 2.5 kHz convention, and the senders were not Matrix stations. The repository's notes use this recording for receiver comparison and draw no fading statistics from it.

The simulator's RS-44 stress pattern is an assumption, not a measurement: an 83 s period with a downlink change of `−D (0.5 + 0.5 sin(2πt/83))^18` dB, `D` being 12 or 23 dB (`src/satellite/health.cpp` L159–160; `_ref/satellite/Astra-6.3/spacecraft-health.md` L102) `[code]`, `[documentation]`. "Actual rotation can be irregular. This pattern is a deterministic stress case."

### 4.3 Replays and simulations

**Fitted to a recording** `[simulated]`. The interleave test applies the 24 December level series, with intervals 4 and 7 set to zero, to a synthetic seven-word transmission in the present layout and requires all seven words and completion for two noise seeds (`tests/test_matrix_interleave.cpp` L33–37, L615–624). The field note's own comparison with the earlier round-chunk layout reports: original order 0 of 2 complete (closed after word 3), across seven words 2 of 2 at 0 dB and at +3 dB; and for raw estimates in the original order, closing after word 3 at 0 dB, the same at +6 dB with words 5 and 6 recovered afterwards, and words 1 to 6 at +12 dB (`measurements/rs44-matrix-20261224/README.md`, "Could the same airtime have worked?"). `[derived]`: with the seven words striped, every word would have received the mean of the seven levels, 0.52 of unity, which is 1.8 dB below what word 1 received and 1.8 dB above what word 6 received.

**Synthetic, known opening** `[simulated]`.

| Test | Geometry | Interruption | Result | Source |
|---|---|---|---|---|
| `--fade-sweep` | 40 copies, 16 ms tones, 2 to 15 words | One 20 s blackout at each word boundary (119 cases) and at 14 staggered offsets; three 60 s blackouts in a 13-word message | 136 of 136; 1,397 DATA words; 680 quiet slots | `tests/test_matrix_interleave.cpp` L264–314; `docs/matrix-modem.md` L2043–2050 |
| `--pass-fades` | One 225.28 s word, 44 copies, ten looks | 60 s at start, middle and end; 120 s in the middle; two phases of 2 s on in 7 s | 7 of 7 | L316–350; `docs/matrix-modem.md` L2052–2058 |
| `--long-fades` | Four and seven 122.88 s words; four words of 128 s or 256 s | One blackout of 105 % of one word plus three fades of 32 dB | All seven cases recovered every word in order and closed on five quiet slots; three of them with a ±93 ppm sample-rate error | `tests/matrix_long_interleave.hpp`; `docs/validation.md` L100–107 |
| Missing group | 16 words, 8 copies, split 7+4+5 | The whole middle group of four words blanked | Words 1–7 and 12–16 reported; four quiet decisions for the lost words; no early close | `tests/test_matrix_interleave.cpp` L352–393 |
| Final word blanked | 1 to 15 words, 8 copies | The whole last physical word slot | Recovered for every length above one; a single word "has no other airtime" | L644–656 |
| HF long words | 14,172 s word at 171 dB; 160,432 s word at 175 dB | 1,800 s and 14,400 s blackouts | Payload and closing quiet recovered, one realisation each | `docs/matrix-modem.md` L2137–2150 |
| Equal-airtime visits | 180 dB path, one, two and four visits | 4,096 s blackout, a 3 dB step, three impulses | One- and four-visit geometries recovered and closed | L2284–2305 |

The guide's caution applies to all of them: "Both sets isolate interruption tolerance with a known opening. They do not measure blind acquisition probability or the complete satellite path" (L2057–2058) `[documentation]`.

**Synthetic, planner and blind receiver** `[simulated]`.

- TO-108 gate: a four-cycle word floor failed. With a 1.6 s opening every 7 s, one lost opening and an 11 s fade of 25 dB, a 28.672 s word recovered both words in 6 of 6 uninterrupted controls and 2 of 6 interrupted replays; the four misses "had no admitted DATA or completion". A 57.344 s word passed 6 of 6 and 6 of 6, which "motivated an eight-cycle floor". "These are short diagnostic series with a fixed gate phase, not delivery odds" (`docs/validation.md` L108–122). A short unprotected word under the gate decoded nothing (`tests/test_satellite_interruptions.cpp` L125–131).
- RS-44 plan at 48 dB-Hz with 8 dB reserve: complete through a 10 s fade of 20 dB at 3 s and near the end of the first word; complete through a 20 s fade of 20 dB with the 20 s setting. "A prolonged complete outage can still erase the entire message": a 60 s blackout from the start produced no DATA and no completion (`tests/test_satellite_interruptions.cpp` L144–162). The research note records the same for the earlier wire order: "In a separate 60 s complete blackout, both Auto words disappeared and no completion was reported" (`relay-interruptions.md`, "Native recovery checks").
- Stressed passes beyond the planner's single gap: RS-44 with three fades of 22 to 27 dB lasting 12 to 17 s, AO-73 with two fades and a frequency ramp, TO-108 with a shortened gate, one fully erased opening and a deep fade; each must recover both words and close (`tests/test_satellite_interruptions.cpp` L224–270).
- Single long word through periodic gaps or a 60 s central blackout, blind receiver, 37 dB-Hz when on: TO-108 at 286.72 s and RS-44 at 491.52 s each delivered the word with five quiet slots (`docs/validation.md` L133–141).
- Loss sweep: 25 two-word replays passed with 3 to 20 dB of added receiver loss on paths that include RS-44 with repeated fades of 22 to 27 dB (`docs/validation.md` L123–132).
- Replay of the archived 26 December recordings with the present receiver "admitted three (NY) and two (NM) words", with the remark "This historical waveform cannot test the new lane permutations" (`docs/validation.md` L175–180) `[measured]`.

No transmission has been made in the present layout. "No transmissions were made to qualify the changed waveform" (`docs/validation.md` L192–256); the field recordings "remain observations of those transmissions, not proof that the new striped layout was used on air" (`docs/matrix-modem.md` L2018–2021) `[documentation]`.

### 4.4 For each failure, what would have changed the outcome

All of this subsection is `[review inference]`.

| Failure | Longer interleaver span | A code across words | Better acquisition | Nothing at waveform level |
|---|---|---|---|---|
| 24 Dec: words 4, 5 and 7 lost, early close, `AB` | Yes, on the evidence available. Striping seven words shares the series' mean level, 0.52, among all words, and the fitted simulation recovers all seven. The recording cannot say whether a real receiver would have decoded at 0.52; word 1 arrived 1.8 dB above that and word 6, 1.8 dB below it, decoded only on a restart | Would help only if at least as many words as the payload needs arrived whole. Three of seven did (four with the restart). A code able to rebuild seven words from three would need rate 3/7 or lower, which more than doubles the airtime | The early close came from two faded words looking like quiet, which is a completion problem, not an acquisition one. With five quiet slots (the present satellite setting) the receiver would not have closed at word 4, but words 4 to 7 would still have been missing unless word 6 decoded in the stream | No |
| 26 Dec, New York: first word missing, `bdpi` | Yes in energy terms: a four-word group leaves each word 86 or 87 of 96 tones after losing the first 48.7 s (0.48 dB). It is not shown that the receiver decodes a group whose opening precedes its capture; the New Mexico first word needed the missing lead-in represented as zero samples | Yes, if the code or an index told the decoder which words it holds. Even without recovery, any start marker or index would have prevented the wrong rendering | Partly. The same audio yielded word 1 once the lead-in was represented, so a receiver able to score a word it joined late would have recovered it at 57 of 96 placements | No |
| 26 Dec, New Mexico: no completion | No | No | No | Yes. The public receiver changed band; this is a capture loss |
| 26 Dec, all sites: nothing with the stock search | No | No | Yes. The carrier lay about 406 Hz (New Mexico) and 1,615 Hz (New York) from the predicted centre, outside the ±291 Hz search | No |
| 23 Dec, RS-44 and JO-97: nothing decoded | Unknown | Unknown | Unknown | The transmitted state or received level is unknown; these are not interruption evidence |
| Simulated 60 s blackout over two RS-44 Auto words | Yes, if the words had spanned well over 60 s. The later single-word 491.52 s case passed the same blackout | Not within two words | No | No |
| Simulated loss of a whole group of four words | No further gain inside the present rule; a group is the unit of loss | Yes. This is the case an outer code over words is for | No | No |

### 4.5 What the repository knows about real interruptions

It knows little, and says so `[documentation]`.

- RS-44: no rotation period and no fade depth has been published; AMSAT warns of "strong signals with short, deep fades" (`_ref/satellite/Fable-5.2/80-situations-moderate-to-worst.md` L79; `40-propagation-fading-and-noise.md` L187–200).
- Rotation periods range from about 20 minutes (AO-7) through 10 to 16 s (FO-29 in 1999) to 2 to 5 s (AO-73); nulls recur every 1 to 8 s on the fast spinners; "No measured depth of rotation fades was found for any satellite", with 10 to 20 dB for seconds at a time allowed as a planning bound (`40-propagation-fading-and-noise.md` L187–200).
- Ground-reflection lobing at a fixed omni antenna: fade periods of 23 to 421 s at 10° elevation depending on height and band; depth not found as a measurement (same note, L202–214).
- Faraday rotation at 2 m with linear antennas: roughly 1 to 6 nulls per pass at low electron content; one operator reported "a long deep fade about every two minutes at VHF" (same note, L180–185).
- Local blockage: "Interleaving and soft decisions can spread short fades across coded symbols... They cannot reconstruct information from an entire word lost to blockage" (`_ref/satellite/Astra-6.3/antennas-and-local-channel.md` L76).
- The FT4 field notes record a possible vertical-antenna null or local blockage on high passes but no fade depth, duration or period (`_ref/satellite/Astra-6.3/field-lessons.md`, read in full).

## 5. What earlier repository research concluded and left open

### 5.1 `_ref/algorithms-matrixModem/fsk-code-identifiability.md`

- **Exact erasure counts** `[documentation]`, noiseless labels and known erasure locations. Four fixed seeds of the 10-bit generator on 16 positions with two copies, 64 tones grouped as 32 two-tone hops: minimum hop distances 28, 27, 28 and 28, so each fixture survives any 26 known hop erasures; one seed is ambiguous for some set of 27. The shortest contiguous run that causes an ambiguity is exactly 30 hops for every fixture. With 31 contiguous hops erased, 249 to 254 distinct messages remain (L21). An ideal nearest-codeword decoder recovers when `2e + s ≤ 26` (L27).
- **Erasure count against duration** (L31–33). A 6 dB example tolerates a 0.77 lost fraction; with independent hop loss at probability 1/2, 32 hops exceed it with probability 0.00105. With the same mean loss but bad runs of mean length 10 hops, the probability is 0.159, and the whole block is lost with probability 1.9 %, which "already rules out a universal 10⁻³ guarantee". "Interleaving can change which symbols are hit by a partial outage. Every interleaver loses the whole block during a block-long outage."
- **"Sizing for burst and capture windows"** (L35–43). One-copy 256-position schedules had minimum hop distances 16, 16, 15, 16, so any 14 of 16 hops may be erased. A candidate layout puts one copy of every label in each successive group of 32 tones with a keyed permutation per group; then every run of 63 slots contains an entire group, and for `L ≥ 2` the first and last copies of a label are at least `32L − 63` slots apart. "Compare that placement with an unconstrained shuffle at the same codebook geometry and energy." For a daily schedule with one usable hour, one hour holds at most 1/24 of the energy, 13.80 dB. For a larger message "an outer code over short independently receivable blocks is a candidate", needing `K` useful fragments in the poorest allowed window and retained verified fragments across episodes.
- **Left open.** The comparison of a round-structured placement with the unconstrained shuffle; any noisy result for the erasure footprints; the outer code. The note warns that streaming-code constructions "do not transfer to Matrix's codebook" and that a burst guarantee "requires an envelope such as a maximum contiguous run in a finite window" (L39, L49).

The present coded MFSK order inside a word is the unconstrained shuffle (2.2), so the `32L − 63` separation does not hold for it `[review inference]`.

### 5.2 `_ref/algorithms-matrixModem/fsk-long-duration.md`, "Interruptions and interleaved visits" (L166–214)

For `L` equal rounds an outage of one round removes `1/L` of each label's exposure wherever it falls; a shorter outage removes at most one visit's worth. "These are exposure statements for equal visits. They do not assert survival for arbitrary recurring outages, independently varying channel weights, or too little total received energy." For the rolling power detector an RF-only outage of fraction `f` costs `−10 log10(1 − f)` dB "when the original support and noise floor are retained". A capture discontinuity invalidates the rolling history, and the calculation then does not apply `[documentation]`.

### 5.3 `_ref/algorithms-matrixModem/fsk-design-study.md`, section 9 (L869–926)

Margins of 3, 6, 10, 13, 16 and 20 dB "tolerated about 57, 77, 87, 90, 91 and 92 % independent flagged erasures" at a 10⁻³ criterion with branches near 0 dB; a design with 18 stronger branches gave 36 to 68 %. "These calculations assume that the decoder knows which observations were erased." A single flagged outage of length `O` in a block of duration `T` removes about `O/T`; the 77 % and 57 % budgets give `T ≥ 1.30 O` and `T ≥ 1.75 O`. "Repetition across blocks for long closures needs a separate message-level delivery and completion model" `[documentation]`.

### 5.4 `_ref/algorithms-matrixModem/fsk-coding-gain.md`

The ten-bit code is within 0.76 dB (known-phase Gaussian noise) and 0.62 dB (independent Rayleigh per tone) of the model's finite-length limit for eight HF schedules, with minimum pair distance 58 to 60 of 64 tones (L15–20). `L` and tone duration "already trade payload rate, collected energy and interleaving span" (L46). "Independent labels in place of repeated ones are a separate equal-airtime option when surviving observations often constrain too few labels... The noisy comparison remains open" (L65) `[documentation]`. The note treats one word; it has no result for a message of several words.

### 5.5 `_ref/algorithms-matrixModem/Fable-5.2/coding-and-message-structure.md` and its coding review

- "A margin spent as stronger dwells and a margin spent as more dwells are different resources. Extra path loss is absorbed by energy per dwell; erased dwells are absorbed by their number" (L112–113).
- "An outage that is flagged costs half as many dB as one that is not" (L117). The review gives the reason: unflagged outage looks cost `−10 log10(1 − ρ)`, flagged ones half as many decibels, and "Flagging outages needs an estimate of signal presence over many looks" (`reviews/review-coding-interleaving.md` L411).
- Block span "about 1.3 times the longest outage to be survived at 6 dB of margin and 1.8 times at 3 dB, with many weak dwells" (L119–120).
- "Diurnal closures of hours cannot be bridged inside a block... They need repeated blocks or an erasure code over blocks, which is a layer above this format" (L123–124). Open items include "An outer layer for outages longer than a block" (L149).
- "Burst and outage tolerance come from sizing rules, not from the format" (L166–167).
- The addendum on lost hops: a block spanning 32 hops survives the loss of half of them at 6 dB and more; "A 3 dB margin tolerates 57 %, too close to one half, and needs about 500 hops"; "That 3 dB does not cover the half-lost case is accepted" (L229–248).
- The review's interleaver section recommends "a keyed pseudo-random assignment of every look... with a spread constraint", warns against periodic interleavers, and adds "Per block. A block's looks stay inside its own calendar slot so that a quiet slot is really empty" (`reviews/review-coding-interleaving.md` L413–422). Its margin table gives, for each margin, the ideal fraction `1 − 10^(−X/10)` (0.50 at 3 dB), the weak-look limit for flagged erasures `1 − 10^(−2X/10)` (0.75 at 3 dB) and design-specific values (L438–461). Caveat recorded there: "Unknown positions with a summed energy metric give no tolerance at all" for interference, while signal outages "follow the ideal column when unflagged".

All `[documentation]`. The "per block" recommendation is the opposite of the cross-word striping later built, which is why a missing lane can no longer certify quiet (2.8) `[review inference]`.

### 5.6 `_appraisal/algorithms-matrixModem/code-identifiability/README.md`

Method and reproduction for 5.1. Short HF hop check: one copy per label gives minimum differing hops and containing span 16/16, 16/16, 15/15, 16/16 over four seeds; two copies give 31/32, 31/32, 32/32, 32/32, so "any 30 erased hops or a single burst of 31 erased hops preserve it". The interleaving example erases hops 8 to 23 of 32: seven symbols keep no copy, 18 keep one, seven keep two, and all 1,024 words stay distinct. "This checks identifiability given known erasures and exact position observations" `[documentation]`.

### 5.7 Satellite notes of the previous pass

- `_ref/satellite/Fable-5.2/80-situations-moderate-to-worst.md`: rotation "nulls recur every 1 to 8 s on the fast-spinning satellites, comparable with one word. Their depth is not measured"; ground reflection gives "fade periods of tens of seconds to minutes at 10°; whole words are lost regardless of frequency accuracy" (L102–103); "the pass is 10 to 20 minutes long, the fades are seconds to minutes apart" (L145); nulls "can remove a further 10 to 20 dB for seconds at a time" (L147). Open: RS-44's rotation period and fade depth on an omni antenna (L168); whether the drift search holds "when the signal also fades every few seconds" (L171).
- `_ref/satellite/Fable-5.2/90-possible-implementations.md`: "Fades remove copies in clusters, not at random" (L95); "Copies help only if spread over more than one fade and not at multiples of the rotation period" (L141); a tracker that assumes continuity is broken by "a deep fade of several seconds" (L89); the first proposed step is to record RS-44's beacon to learn "the rotation fades" before transmitting (L163).
- `_ref/satellite/Astra-6.3/relay-interruptions.md`: for a 2 s on, 5 s off gate a 1.536 s word can vanish entirely and the asymptotic loss is 2/7, 5.44 dB; the planning rule recorded there (two cycles per word for TO-108) is superseded in the code by eight cycles; "A whole-word loss can still look like silence."

All `[documentation]`.

### 5.8 Other files that mention interleaving

A search of `_ref` and `_appraisal` for "interleav" finds 120 files outside this pass's directory. Those not opened are listed in section 10. By name, the ones most likely to bear on this question are the earlier research passes on the Matrix waveform (`_ref/algorithms-matrixModem/Opus-5.5/*`, `Sol-6.2/*`), the interference note (`Fable-5.2/othr-and-interference-tolerance.md`), `fsk-reconciliation.md`, and the block-reception appraisal.

### 5.9 What the earlier research leaves open, taken together

`[review inference]`.

1. No calculation or test ties a margin in decibels to a guaranteed lost fraction for the code and detector actually built. The 57 to 92 % figures assume flagged erasures and independent losses; the planner assumes unflagged losses and one gap.
2. The round-structured order inside a word that the identifiability note proposed was never compared with the shuffle, and coded MFSK uses the shuffle.
3. The outer layer over words is named as needed in four documents and specified in one sentence; nothing is designed.
4. No noisy result exists for the code under a long contiguous erasure with fewer than all labels surviving, for the present 32- and 64-position coded waveforms.
5. No measured distribution of fade depth and duration exists for any relay used.

## 6. Every situation in which the present structure gives less than whole-message interruption tolerance

"Whole-message tolerance" here means that every word's tones are spread over the whole transmitted message, so that a loss of any part of the message costs every word the same share. Items are `[code]` for the reason and `[review inference]` for the classification.

1. **Any message of more groups than one.** More than seven words at width seven, more than four at width four, more than two at width two. A word's tones stay in its group (`modem.hpp` L327–340, L360–367).
2. **Balanced tail groups.** Eight words become 4+4 and 16 become 7+4+5, so some words span only four word periods although the profile allows seven (L334–339).
3. **A single trailing word at width two.** An odd count leaves the last word alone (L337; `docs/matrix-modem.md` L1978–1979).
4. **A single-word message.** Width one; the spread is the word itself (L332–333). Its internal order is one keyed shuffle with no guaranteed separation of copies (`modem.cpp` L893–896).
5. **Words longer than half the history budget, or with too many copies per group.** Width one above 71.68 s (one look, 16 ms tones), 143.36 s (two or four looks at 62.5 Hz; one look at 31.25 Hz), and about 512 s (ten looks or more); also above 140 copies below ten looks and above 100 copies otherwise (L313–314, L323).
6. **Ten-look words with 25 or more copies.** Lane cap four (L321–322).
7. **One- and two-look words with fewer than seven copies.** Lane cap `clamp(copies, 4, 7)` (L321).
8. **Coded MFSK with frequency hopping.** Width one (L311). Mid-rate 31.25 Hz coded MFSK cannot hop at all (`modem.cpp` L632).
9. **Every profile that is not coded MFSK.** Long-hold rolling HF words, the wide-offset and EME holds, the experimental two-tone hopping profile and the sub-9 kHz profile: width one (L311). They spread only inside one word, by 1 to 64 equal visits, or two rounds below 9 kHz.
10. **Sub-9 kHz with one copy.** No spreading in time of any kind beyond the word's 32 tones (`modem.hpp` L43–48; `modem.cpp` L827).
11. **A group that contains an explicit quiet transmit slot.** The group is sent unstriped (`tone_observation.hpp` L95–105).
12. **A transmission from, or to, a build with a different rule.** The width is part of the wire order. A 25 December build sends 122.88 s words unstriped; an older receiver cannot decode a striped group (`docs/matrix-modem.md` L1957–1960).
13. **Loss of a whole group.** All its words are gone and nothing rebuilds them, because there is no code across words (2.9).
14. **Loss of the start before capture begins.** The 26 December late-start control lost the first word even though 57 of its 96 placements were on the recording. Whether a striped group whose opening precedes the capture is recovered was not established by anything read.
15. **Loss that imitates the end.** Enough consecutive lost words look like quiet slots: one or two on the Console, five on satellite calendars (`message.hpp`). The 24 December replay closed this way.
16. **A capture discontinuity.** The receiver resets its lock (`receiver.cpp` L6000–6034), and for the rolling detector the history is invalidated (`fsk-long-duration.md` L187–189).

What the evidence favours and rules out, as inference only. It favours treating the message, not the word or the group, as the unit over which energy is spread, since both on-air failures were of words that had neighbours with energy to spare. It rules out relying on the per-relay design gap as the measure of tolerance, since the recorded RS-44 fade lasted about 41 s against a 10 s allowance. It shows that any wider spreading has a receiver price already visible at seven words: history, clock trials, cutoff and listening time all grow with the span. It does not show which construction pays that price best.

## 7. Constants a later calculation needs to reproduce the present layout

All `[code]`, `include/datapump/matrix/modem.hpp` unless another file is named.

| Quantity | Value | Lines |
|---|---|---|
| Candidate words, labels per word | 1,024; 32 | L50–51 |
| Tones per word | `32 × copies` | L571 |
| Sample rate of coded MFSK | 8,000 complex samples per second | `src/matrix/modem.cpp` L627; `tests/test_matrix_interleave.cpp` L275 |
| Base look | 128 samples; 256 for `mid_15_31` | L278, L295–297 |
| Tone duration | `mfsk_looks × base look` | L573 |
| Look counts | 1, 2, 4, 10, 20, 40, 80, 160 (dense list adds 5) | L279–280 |
| Projection hop | base/4 for one look; base/2 up to ten looks; base above | L299–302 |
| Maximum width | 7 | L308 |
| History budget | `35,840 × hop` below ten looks; `min(128,000 × hop, 1,024 s)` otherwise | L309, L313–314 |
| Lane cap | `clamp(copies, 4, 7)` for one or two looks; 4 for ten looks with 25 or more copies; else 7 | L321–322 |
| Round cap | `(280 or 200) × 32 / tones`, 280 below ten looks | L323 |
| Width | `max(1, min(lanes, rounds, budget / word samples))`; 1 without coded MFSK or with hopping | L311, L324–325 |
| Group split | full groups from the front; last two split `left = (d + tail)/2`, or 2 when `d = 2` | L330–340 |
| Visit permutation | lane 0 at width 7: `31 − v`; lane 0 otherwise: stride = width; other lanes: stride `6 + (w−1)(w−2)/2 + lane`; `stride × v mod 31`, with 31 fixed | L344–351 |
| Rotation hash | `x = (stripe+1) × 0x9e3779b9; x = (x ^ x>>16) × 0x85ebca6b; (x ^ x>>13) mod w`, 32-bit unsigned | L355–359 |
| Slot | `stripe × w + (lane + rotation) mod w`, `stripe = 32⌊i/32⌋ + visit` | L360–367 |
| History span | `width × word samples` | L368–370 |
| Receiver history | `span + 1024 × look + 4 × tone + span/2500`; rows `= history / hop + 1` | `src/matrix/coded_mfsk.hpp` L433–436, L452 |
| Clock trials per width | radius `= word × width × ppm / ((10⁶ − ppm) × hop)`; one trial to 0.5; odd `n` with radius ≤ `1.5(n−1)`; maximum 11; single-layout 1 or 9 | L288–289, L396–403 |
| Search count | sum of trials over widths 1 to width | L407–411 |
| Listening after a miss | `mfsk_following_depth`, `receive_quiet_span` | L374–391 |
| Quiet slots | 1 or 2 (Console), 5 (satellite) | `include/datapump/matrix/message.hpp` |
| Order inside a coded word | keyed Fisher–Yates over all `32 × copies` slots | `src/matrix/modem.cpp` L893–896 |
| Blind groups batched | up to 32; limit `clamp(4096 / trials, 4, 32)` | `src/matrix/receiver.cpp` L65, L68, L5775 |
| Work caps | satellite calendar 1.0 each, seven calendars; long-hold visits 3.0 | `satellite_link.cpp` L277; `receiver.hpp` L32; `link_plan.cpp` L42 |
| Interruption charge | `surviving_fraction`; `(1 − 10^(−M/10))/3` | `link_plan.cpp` L1703–1725 |
| Default gaps | RS-44 10 s; AO-73 1 s; TO-108 2 s on in 7 s | `satellite_link.cpp` L184; `health.hpp` L18–20 |
| Pass targets | RS-44 480 s; JO-97 225; AO-7 540; AO-73 270; FO-29 420; TO-108 270 | `satellite_link.cpp` L218–225 |

## 8. What this review does not establish

- **Any reception probability.** Every figure marked `[derived]` is a count of tones or a planning formula. None says whether a word decodes.
- **That the present layout works on the air.** It has never been transmitted. The only evidence for it is synthetic, mostly with a known opening.
- **That striping would have rescued the 24 December message.** The fitted simulation and the mean level say it is plausible. The recording cannot test a layout that was not sent.
- **The receiver's behaviour when it joins a striped group late.** Not found in any test read.
- **The current cost of the seven-width receiver.** The throughput tables predate it; the figures given here are row counts and trial counts, not timings.
- **The waveforms Auto actually selects today for each relay and word count.** The planner was not run. Only the two recorded field waveforms and the documented examples were used.
- **Fade statistics.** The repository has one seven-point level series for a Matrix transmission, one table of FT4 reports, operator accounts and assumed stress patterns.
- **Anything about the sub-9 kHz or long-hold detectors under interruption beyond the cited planning rules and the few simulated realisations.**
- **That the line numbers will hold.** They are for commit `9896a34f`.

## 9. Files not read

Read only in part, with the parts read:

- `docs/matrix-modem.md` (8,839 lines): L1951–2345, L3131–3176, L7585–7645. The sections on preferred rates, DSP workspace and hopping were not read.
- `docs/validation.md` (33,624 lines): L1–283, L1017–1037, L1575–1640, L15002–15040. Other Matrix entries, including "Fixed-dial Matrix reception" and "One-way relay planning and receive windows", were not read.
- `docs/matrix-satellite.md` (2,748 lines): L424–620 and short passages near L1088, L1303 and L1374. "RS-44 acquisition replay" was not read.
- `src/matrix/receiver.cpp` (6,269 lines): L596–865, L1060–1128, L4720–4780, L4940–5060, L5540–6070.
- `src/matrix/modem.cpp`: L196–285, L380–470, L560–1039. `src/matrix/link_plan.cpp`: L1–130, L596–616, L1440–1596, L1690–1725, L1960–2430, L2740–2760, L2924–2940. `src/matrix/coded_mfsk.hpp`: L28–102, L385–474, L570–734, L830–898. `src/matrix/workspace.cpp`: L90–200. `src/matrix/tone_observation.hpp`: L1–260.
- `_appraisal/matrixModem-FSK.md`: L1–414 and L483–502. Receiver search, detector display, simulation and processing limits (L415–482, L503–627) were not read.
- `_ref/algorithms-matrixModem/fsk-design-study.md`: section 9 only. `fsk-long-duration.md`: L166–214 only. `Fable-5.2/coding-and-message-structure.md`: L100–248 and search hits. `Fable-5.2/reviews/review-coding-interleaving.md`: L406–461 only.
- `_ref/satellite/Fable-5.2/80-situations-moderate-to-worst.md`: L74–106 and L140–172. `90-possible-implementations.md`: search hits and L136–141. `40-propagation-fading-and-noise.md`: L180–214 and headings.
- `tests/test_matrix_interleave.cpp`: L20–62, L150–437, L596–690. `tests/test_satellite_interruptions.cpp`: L84–165, L222–270. `tests/matrix_long_interleave.hpp` and `tests/matrix_interleave_large_ring.hpp`: comments and assertions only.
- `_ref/satellite/Astra-6.3/`: `rs44-highland-reception.md`, `rs44-evening-pass.md`, `hf-matrix-replay.md`, `spacecraft-health.md`, `health-rs44-qo100.md`, `ft4-received-levels.md`, `one-way-link-margin.md`, `rs44-remote-check.md` by search hits and short passages. `Modem-Link-Planning.md`, `FURTHER-agents.txt`, `_tests-MatrixModem.md` by search hits.

Not opened at all:

- `tests/matrix_rs44_replay.cpp`, `tests/matrix_pass_bank.hpp`, `tests/test_satellite_transfer.cpp`, `tests/test_matrix_simulation.cpp`, `src/matrix/simulation.cpp`, `src/matrix/audio.cpp`, and `src/gui/matrix/*` other than the cited parts of `satellite_link.cpp` and `test_suite.hpp`.
- `_ref/algorithms-matrixModem/fsk-reconciliation.md`, `fsk-soft-combining.md`, `fsk-timing-coverage.md`, and the `Opus-5.5` and `Sol-6.2` research directories.
- `_appraisal/algorithms-matrixModem/block-reception/README.md`, `short-message-energy/`, `fsk-lattice/results/` (sections 15 and 16 are cited by documents read), `othr-interference/`.
- `_ref/satellite/Astra-6.3/measurements/jo97-matrix-20261223/README.md`, `rs44-auto-field.md`, `rs44-legacy-field.md`, `jo97-live-reception.md`, `lasarsat-live-reception.md`, `matrix-coverage.md`, `contact-planning.md`, `transponder-budget.md`.
- The audio recordings and the remaining result text files of the 26 December directory (`NY-wide.txt`, `NM-wide.txt`, `NM-fine.txt`, `NY-fine.txt`, `WV-*.txt`, `beacon-window.txt`).
- This pass's `calc/*.cpp` sources. Only two of their output files were read, for cross-checking.

## 10. Sources named but not opened

The repository documents read cite these; none was opened, in keeping with the rule against web access.

- AMSAT's RS-44 and TO-108 pages; the 2023 Radio Amateurs of Canada account of RS-44 fades; the AMSAT-UK AO-73 report of December 2023 (cited by `health-rs44-qo100.md`, `relay-interruptions.md`, `docs/matrix-satellite.md`).
- Fong et al., "Optimal streaming codes under burst and arbitrary erasures", arXiv 1801.04241; Kas Hanna et al. (2023), arXiv 2302.08644; Huang et al. (2025), arXiv 2509.01894; Liva, Paolini and Chiani (2013), doi 10.1109/TCOMM.2013.032013.120504 (cited by `fsk-code-identifiability.md`).
- Divsalar and Pollara (1995), Ramsey (1970), Forney (1971), Viterbi (1982), Baum and Pursley (1992, 1997) (cited by `review-coding-interleaving.md`, which itself marks some as recalled, not re-read).
- Boutros et al., block-fading LDPC, arXiv 0710.1182; Wiesmayr et al. (2024), arXiv 2410.21267; Polyanskiy, Poor and Verdú (2011); Yang, Durisi and Polyanskiy (2016); Gómez-Vilardebó et al. (2024), doi 10.1109/JSAC.2024.3365881 (cited by `fsk-coding-gain.md`).
- ITU-R P.681-11 and the Vogel and Goldhirsh balloon experiment (cited by `antennas-and-local-channel.md`); Pu et al. (2025), doi 10.1029/2025GL116075 and ITU-R P.372 (cited by `fsk-long-duration.md`).
- The reviews of the previous satellite pass that notes 40, 80 and 90 summarise (`reviews/review-propagation-fading-scintillation.md` and others).

## 11. Contradictions and doubts

**Against the research brief.**

1. The brief says "Inside a word the copies are spread in rounds over the word." For coded MFSK, which is the family that stripes, the order is one keyed shuffle of all `32L` slots with no round structure (`src/matrix/modem.cpp` L893–896; `_appraisal/matrixModem-FSK.md` L86). Rounds one full round apart exist only for the hopping profile, the two-visit sub-9 kHz word and long-hold words with several copies (L882–892).
2. The brief gives the group limit as "35,840 search rows or 1,024 s". The code has three limits. The history budget is 35,840 rows times a hop of 4, 8 or 16 ms below ten looks (143.36, 286.72 or 573.44 s), and the smaller of 128,000 rows times the hop and 1,024 s from ten looks; in addition there is a lane cap of four to seven and a cap of 280 or 200 rounds per group (2.3).
3. The brief says a receiver "joined after the first word" on 26 December. The record says New Mexico and New York "joined during the first word", 48.7 s into its 122.88 s. The wrong text arose because the first word was not scored, although 57 of its 96 placements were recorded.
4. The brief lists the long-hold profiles as having no cross-word interleaving. That is correct, but they do have spreading inside the word, by up to 10, 16 or 64 visits depending on the route.
5. The brief's default of 13 dB for satellite use is confirmed. The planner's own default is 3 dB.

**Inside the repository.**

6. `_ref/satellite/Astra-6.3/relay-interruptions.md` states the TO-108 rule as two cycles per word and tabulates plans (for example RS-44 with 40 copies, 20.48 s, 49.0 % lost tones) for the earlier wire order. The code now requires eight cycles and a different placement. `docs/matrix-satellite.md` L584–586 notes this; the research note itself is not annotated.
7. The specification's "Interleaver span and lost hops" section does not describe cross-word striping, and its "Interleaving across a long message" paragraph describes a mechanism that does not exist. A reader of the specification alone would not learn the present wire order.
8. The coding review recommended that "a block's looks stay inside its own calendar slot so that a quiet slot is really empty". The implementation spreads looks across slots and compensates with uncertain decisions and longer listening. No document records that this recommendation was weighed and set aside.
9. `tests/matrix_interleave_survival.hpp` says the previous round-chunk interleaver "guaranteed 928 at depth four through 20 s and 736 at depth seven through 60 s". The present table gives 966 and 743. The present layout is therefore slightly better on this count, but the earlier figures were guarantees for width limits that were themselves different, so the comparison is not like for like.
10. The planner's comment "An isolated gap cannot erase more placements after spreading them across several words" (`link_plan.cpp` L2305–2306) is true per word but the planner still charges the single-word figure `surviving_fraction(active, tone)` for one gap, which is the width-one loss. For a striped message this over-charges a short gap and says nothing about a long one `[review inference]`.

**Doubts about this review's own readings.**

11. That the 26 December field build used the 25 December rule is inferred from "interleave 1" and the arithmetic of that rule. The build is identified in the record only by a library hash.
12. The description of receiver behaviour rests on parts of a 6,269-line file. Paths that were not read may treat late joins, quiet slots or missing lanes differently.
13. The effect of acquisition trains on group boundaries (2.4) was read from the transmit helper only and not traced through a transmission.
14. The reading of the Highland FT4 table as station-specific fading rests on two stations and decoder estimates.
15. The row and megabyte figures in 2.8 cover one term of the workspace formula. The device scoring workspace and address banks are additional.
16. Statements cited to `docs/validation.md` L192–256 (the 25 December entry), to `docs/matrix-satellite.md` and to the receiver source were read early in this review and were not all re-checked line by line at the end. The 26 December validation entry, the width rule, the planner charge and the field records were re-read before writing.

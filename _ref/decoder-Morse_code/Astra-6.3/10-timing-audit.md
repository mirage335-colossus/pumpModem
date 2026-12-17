# How irregular are the marks inside one word?

**Exploratory reanalysis, 17 December 2026.** This chapter uses real receiver-derived annotations, then asks a separate question about text under a deliberately erased boundary. It contains new calculations. No radio signal was decoded. The word *group* below means a space-delimited string in a reference excerpt. Some groups are cut by the crop, some are calls, fragments, abbreviations or numbers, and the boundary labels themselves can be wrong.

**Two results matter for research design.** Even when adjacent groups have identical spelling, their observed dash-to-dot ratios differ. The upper tail of the ratio distribution also differs greatly between two public sources. A proposed simulator fitted to one of them could make a very poor test of a receiver intended for the other. The [context experiment](#what-a-single-missing-boundary-can-reveal) finds a real regularity in the annotation text and shows a predictable failure on unfamiliar strings.

## Exactly what was counted

1. [parsimo2010, cw-morse1, revision 74b21bb](https://huggingface.co/datasets/parsimo2010/cw-morse1/tree/74b21bb270716bbc78659eb51fa16f8641a1962c) supplies the [dataset card](https://huggingface.co/datasets/parsimo2010/cw-morse1/blob/74b21bb270716bbc78659eb51fa16f8641a1962c/README.md), [terms and attribution](https://huggingface.co/datasets/parsimo2010/cw-morse1/blob/74b21bb270716bbc78659eb51fa16f8641a1962c/LICENSE.md), [indexing code](https://huggingface.co/datasets/parsimo2010/cw-morse1/blob/74b21bb270716bbc78659eb51fa16f8641a1962c/tools/index_clips.py) and [checksums](https://huggingface.co/datasets/parsimo2010/cw-morse1/blob/74b21bb270716bbc78659eb51fa16f8641a1962c/SHA256SUMS). The annotation database matched the published SHA-256. The complete database contains held-out text. Only the view `training` (train split, accepted reference) and its linked mark rows supplied observations. No validation, test, guard or original-holdout text was used. All train rows checked here carried the contributor's `owner-authorized` designation. The stated purpose is CW receiver training and evaluation. There is no blanket open license. This analysis publishes aggregate diagnostics, with no clips, call list or raw transcript archive.
2. [Hindman & Cantley, TEMPO (2026), experiment 4](https://doi.org/10.1088/2634-4386/ae84f7) supplies a separate comparison. Four unmodified [published arrays at cfd4057](https://github.com/tessercode/tempo/tree/cfd40576c9803e06e19678f16734cb06d45e5d45/analysis) give per-word ratios and speed factors, separately for the main and QRQcw sets. The [archival record](https://doi.org/10.5281/zenodo.20648716) is an alternative entry point. The audio itself was not used. The arrays for speed and ratio have **different lengths**. No row-wise pairing or assumption about the ordering of words within recordings was made.

The two sources answer different questions. Neither has independently synchronized mechanical-contact measurements for these observations. The calculations below evaluate the supplied annotations **as supplied**. The interval studies are descriptive. The boundary study is a counterfactual text experiment. Neither is a prospective held-out evaluation of a receiver.

| Selection in cw-morse1 | Remaining observations |
| --- | ---: |
| Accepted training clips, 36 source recordings and as many distinct PCM hashes as clips | 124,515 clips |
| At least one mark row | 118,317 clips, 1,665,945 marks |
| Exclude 5,323 clips containing anything beyond A–Z, 0–9 and spaces | 112,994 clips |
| Require every symbol and mark index and mark kind to agree with the International Morse spelling, ignoring literal spaces in symbol numbering | 112,994 clips, 1,551,968 marks |
| Split the aligned text at spaces | 197,528 groups, 17,252 distinct strings |
| At least one dot and one dash | 180,071 groups |
| At least two of each, the main within-group sample | 135,405 groups |

The code checks positive lengths, a missing first gap and exact consistency of every later gap with adjacent timestamps. The first gap is unobserved, not zero. Integer microseconds come from rounding edge times in the guide. They say nothing about physical accuracy at the microsecond level. The SQLite file has `recordings`, `clips`, `marks` and a `training` view. Use the appropriate Parquet files for fields such as `measurements_json` and for the separate receiver sessions. The index is sufficient here.

Zero spelling mismatches after filtering is an **internal consistency check**. It is quite possible for the inferred text and the guide generated with it to agree and both be wrong. The card describes mostly agreement-based acceptance and warns against treating unlabelled windows as silence. The associated project's [review history](https://github.com/parsimo2010/MorseDecode/blob/c5f695193215275fe34e8ebea6b604b69c665cab/benchmarks/cw/review/README.md), [consensus logic](https://github.com/parsimo2010/MorseDecode/blob/c5f695193215275fe34e8ebea6b604b69c665cab/benchmarks/cw/review/dec12/consensus.py) and [timing review](https://github.com/parsimo2010/MorseDecode/blob/c5f695193215275fe34e8ebea6b604b69c665cab/benchmarks/cw/review/dec12/timing_review.py) show why selection matters. Some procedures require compatible patterns and edges, assess local timing, and veto ambiguous groups. For example, the published `keep` routine cuts at a proposed space shorter than 5.1 local units or a proposed non-space longer than 4.7. It also screens short fragments and requires both mark kinds in retained runs. Its local unit and the clip unit used below need not agree. This could suppress exactly the overlap one would like to study. A separate audit described in the project used two independent-context language-model readers and acoustic adjudication, changing five of 145 earlier references. Agreement between such readers is not independent confirmation by the sender. The code is evidence of procedures used by the project. No claim is made that every row in this release passed exactly those steps.

Dependence is substantial. The aligned clips map to 41,525 distinct source/window pairs. Different crops or frequency channels can share a parent. Distinct hashes do not establish independent messages. The main ratio sample has 34 contributing masters and **50,593 groups from the largest alone**. One master can contain many operators and one operator can occur in multiple masters. All pooled quantiles below give each eligible observation equal weight. For a sensitivity check, the median of the 25 master-specific medians with at least 100 qualifying groups each is 2.956. Their individual 90th percentiles have a 10th to 90th percentile range of 3.177 to 3.618. These are descriptive contrasts, without a population confidence interval.

## Ratios and spread within groups

For group g take the arithmetic means d and D of its dot and dash lengths in the guide. Define r = D/d. This is dimensionless. It is **not** a mean of all pairwise quotients, a ratio of two recording-wide sums, or the ratio of a particular adjacent pair. No nominal speed estimate enters r. The first and last percentiles describe tails of a selected sample, not minimum or maximum possible values.

| Observation or sensitivity check | n | p01 | p10 | Median | p90 | p99 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| cw-morse1, at least one of each | 180,071 | 2.425 | 2.725 | 2.950 | 3.343 | 4.307 |
| At least two of each | 135,405 | 2.486 | 2.740 | 2.947 | 3.290 | 4.187 |
| At least four of each | 53,449 | 2.551 | 2.754 | 2.934 | 3.206 | 3.942 |
| Two of each or more, exclude first and last groups | 20,372 | 2.528 | 2.749 | 2.937 | 3.197 | 3.914 |
| Two of each or more, first aligned clip by ID per source/window, all eligible groups in it | 46,368 | 2.455 | 2.744 | 2.958 | 3.302 | 4.313 |
| TEMPO main, released r vector | 27,323 | 2.336 | 2.729 | 3.033 | 5.011 | 9.644 |
| TEMPO QRQcw, released r vector | 15,385 | 2.309 | 2.732 | 3.048 | 4.079 | 7.402 |

At r > 5 the counts are 424 of 180,071 mixed groups in cw-morse1 and 2,754 of 27,323 words in TEMPO main. A common central value near three hides a large difference. Neither ratio is an estimate of the frequency of poor fists. A disproportionately short inferred dot, wrong element label, extra transient, two senders in a segment or a genuine long manual dash could inflate r. The key mix, channel, text mix, segmentation, number of elements and admission rules are not matched. More observations per group can reduce estimator noise **and** select a different population.

The speed-factor arrays in TEMPO give 34,443 main and 17,868 QRQcw values. For reference WPM divided by word WPM the main median is 1.000, p90 is 1.176 and p99 is 3.395. A large value means a slower inferred word. The ratio array and speed array cannot identify which word was simultaneously slow and highly weighted without a join key.

A complementary measure is the longest divided by shortest mark **of the same kind in the same group**.

| Class and selection | Groups | Median | p90 | p99 |
| --- | ---: | ---: | ---: | ---: |
| Dot, main sample | 135,405 | 1.104 | 1.301 | 1.682 |
| Dash, main sample | 135,405 | 1.038 | 1.154 | 1.531 |
| Exactly two dots, at least two dashes | 23,271 | 1.049 | 1.191 | 1.452 |
| Exactly two dashes, at least two dots | 32,684 | 1.021 | 1.113 | 1.326 |

The range statistic increases with opportunities for extremes. The last rows hold the number of opportunities fixed but concern different strings. A given millisecond error also represents a larger *fraction* of a dot. For example, two nominally equal 60 ms marks measured as 55 and 65 ms give a ratio of 1.182. The same errors on 180 ms marks give 185/175 = 1.057. The table does not establish more precise motor control of dashes.

## Do dots and dashes change together?

A correlation between absolute dot and dash lengths across a mixture of speeds can be high even for entirely independent residual errors. Instead, compare two portions A and B of the same excerpt. Measure x = log(d_B/d_A), y = log(D_B/D_A). A common rate change gives x = y in the ideal scaling model. The larger r divided by the smaller r is exp(|y − x|). Compute both ordinary Pearson correlation of the changes and Spearman correlation of their average ranks, across eligible pairs.

| Pair definition, at least two of each mark in each portion | n | Pearson | Spearman | Median larger/smaller r | p90 | p99 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Split each group after floor(character count / 2) | 32,318 | .089 | .013 | 1.026 | 1.097 | 1.255 |
| Same split, interior groups only | 4,566 | .032 | .016 | 1.024 | 1.089 | 1.244 |
| Adjacent groups in the same clip | 36,312 | .539 | .133 | 1.023 | 1.085 | 1.216 |
| First eligible adjacent pair by clip ID and position per source/window | 14,964 | .470 | .122 | 1.027 | 1.099 | 1.251 |
| Adjacent groups with identical spelling | 3,096 | .495 | .106 | 1.019 | 1.070 | 1.165 |
| Adjacent groups with different spelling | 33,216 | .542 | .136 | 1.023 | 1.087 | 1.219 |

No pairing crosses a clip or skips over an ineligible intervening group. Neighboring pairs can share a group. The first-by-ID sensitivity check does not guarantee chronological order or independence. Identical spelling controls composition better than an arbitrary neighboring pair. It can select repeated macros or common short calls. A clip can also straddle a reply or a frequency collision.

**Interpretation.** In this archive the two halves of a group show little consistent rank association in the changes, although r itself varies. Across adjacent groups the linear association is much stronger than the rank association. Infrequent joint shifts can affect the two summaries very differently. Distinguishing real rate changes, excursions in edge estimation, different devices and source changes would require the corresponding contact and audio traces. Even a zero correlation of these averages would not establish independent element timing. This comparison does not estimate the covariance of a particular operator's individual, successive dot and dash motor errors. It supplies a reproducible observation for a timing model to try to explain.

## Gap evidence with privileged timing information

Compute u per clip as the median of mark durations after dividing guide-labelled dashes by three and leaving guide-labelled dots unchanged. This deliberately supplies the correct mark *labels according to the reference* and uses the full clip. Compare gap/u with arithmetic midpoints 2 and 5, assigning equality upward. The classes come from symbol indices and literal spaces. Exclude the missing first gap. This tests consistency of a fixed timing rule with the annotation, without demodulation or onset search.

| Reference gap | n | p01 | Median | p99 | Assigned inside character | Assigned between characters | Assigned between groups |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Inside character | 1,048,345 | 0.624 | 0.982 | 1.547 | 1,046,850 | 1,495 | 0 |
| Between characters | 306,095 | 2.052 | 2.995 | 5.327 | 2,419 | 298,505 | 5,171 |
| Between groups | 84,534 | 4.644 | 6.953 | 38.867 | 0 | 1,836 | 82,698 |

The rows total 1,438,974 gaps, exactly one fewer gap than mark per aligned clip. The upper tail of intercharacter gaps crosses the lower tail of group gaps. Here, lengthening a character break into a word break accounts for more disagreements than any other single cell. A long gap can be deliberate spacing, a pause, missing material or a change of station. The matrix should never be advertised as blind receiver accuracy, even for this collection. Duration-informed labelling makes a favorable comparison partly circular.

## What a single missing boundary can reveal

In these 197,528 groups the ten most frequent spellings account for 41,526 occurrences. Literal examples include 10,707 `CQ`, 5,898 `TU`, 3,065 `TEST`, 2,849 `DE`, 1,841 `5NN`, 35 `599`, 87 `QTH` and 59 `NAME`. The counts do not identify their roles. They do make a generic prose dictionary an implausible stand-in for this particular mix. A different event or a casual conversation collection could reverse the ranking.

**Constructed test.** Supply every dot and dash, the group edges and all but one internal gap class. For every position where changing that gap alone gives another valid A–Z or 0–9 spelling, create a two-way choice. For instance, `TE` and `N` both contain dash then dot, so `TEST` competes with `NST`. Include the inverse choice when the reference contains an internal gap. Never move a group edge. Each eligible site is counted once per occurrence. Source recordings are left out one at a time, counts for the decisions come entirely from the other training masters.

- The **local rule** compares raw occurrence counts of the one merged character and the corresponding adjacent two characters inside groups. Ties favor the merged character. This deliberately simple rule generally favors a single character.
- The **whole-group rule** compares occurrences of the two complete spellings, falling back to the local rule on ties. It gets no extra waveform evidence. The entire surrounding spelling is supplied, including future characters.

| Sites by actual reference | Sites | Local errors | Whole-group errors | Corrected | Spoiled |
| --- | ---: | ---: | ---: | ---: | ---: |
| All | 1,075,668 | 76,580 | 36,554 | 45,020 | 4,994 |
| Actual gap inside a character | 999,153 | 3,928 | 6,360 | 2,446 | 4,878 |
| Actual gap between characters | 76,515 | 72,652 | 30,194 | 42,574 | 116 |
| True group seen in another master | 812,633 | 60,328 | 19,447 | 45,020 | 4,139 |
| True group absent elsewhere | 263,035 | 16,252 | 17,107 | 0 | 855 |
| At least one digit in the true group | 534,957 | 15,477 | 8,539 | 7,835 | 897 |

Rows below the total describe different partitions and overlap. The overall site disagreement drops from 7.12% to 3.40%. An even simpler rule that always joins makes 76,515 errors, slightly fewer than the local frequency heuristic. Most gains recover character breaks, at the cost of more false splits. Across 34 masters with sites, 32 show a net gain and two tie. The median by master is 3.52 percentage points. These are descriptive properties of the corpus and chosen erasure task. Repeated groups contribute many sites. The masters can share senders, events, and styles.

**Why the zero matters.** When the true spelling has zero count, this specific whole-group rule can only tie the local decision or prefer the wrong alternative. Its zero corrections on unseen words follow from its definition. The 855 reversals measure one cost of applying it anyway. A spelling model with backoff, a repetition cue from the current exchange, or stronger timing evidence could behave differently. Numeric-containing groups are not a labelled set of callsigns or serial numbers.

The test supplied the location of a single ambiguity, gave perfect neighboring reference characters and removed the concerned timing evidence entirely. Real errors can cluster, involve different marks or arise before any word is found. These results do not predict character error, word error, end-to-end gain, or performance on unknown senders. They make an explicit case for measuring both repairs **and introduced errors**, with an open path for rare content, in the [evaluation protocol](08-study-design.md).

## Does the preceding group help?

This extension was chosen after seeing the unfamiliar-word result. Consider only the 445,115 sites with an immediately preceding group in the **same clip**. Again give the rules the exact preceding spelling. Compare two alternatives separately with the whole-group rule, without combining them.

1. **Pair counts.** Compare counts of the previous and candidate group as an ordered pair in all other masters. Fall back to the whole-group rule on ties. This asks whether local phrase order contributes beyond frequency of individual groups.
2. **Exact repeat.** If either candidate exactly matches the previous group, select it. Otherwise use the whole-group rule. This asks whether very local memory can supply a spelling missing from the external counts. It is intentionally too confident about repetition.

| Sites with previous group | Sites | Whole-group errors | Pair repairs | Pair damage | Repeat repairs | Repeat damage |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| All | 445,115 | 13,544 | 1,732 | 775 | 216 | 70 |
| True group seen in another master | 339,169 | 7,146 | 1,732 | 775 | 89 | 70 |
| True group absent elsewhere | 105,946 | 6,398 | 0 | 0 | 127 | 0 |
| Previous and true groups identical | 26,531 | 216 | 53 | 6 | 216 | 0 |
| They differ | 418,584 | 13,328 | 1,679 | 769 | 0 | 70 |

Pair counts leave 12,587 errors and the repeat rule leaves 13,398. Among the 31 masters contributing sites, pair counts improved the total in 23, tied in six and worsened it in two. Exact repetition improved 19, tied in nine and worsened three. Gains from separate alternatives cannot be added. The eligible sites here have a different mix from the first experiment.

The repeat rule rescued 127 cases whose true spelling never appeared in another master. A reader with access to a previous occurrence can use information unavailable to a static dictionary. On genuine repeats this rule is correct by construction because the earlier spelling was supplied. Conversely, all 70 damaged decisions were in changed groups. No repeat damage on the unseen subset is a property of this sample. There is no such guarantee. Repeated groups can be calls, macros, cropping artifacts or ordinary text. No role or sender identity was inferred. A transcription error in the first occurrence could propagate, and a correction could look very much like a repeat. A meaningful signal experiment would carry uncertainty in the first copy, compare same and changed repetitions, and include calls that differ by one element. A pair of neighboring strings gives no evidence of how well a model of complete turns would work.

## Reproduction

The retained [standard-library analysis](timing_audit.py) and [complete output with input hashes](timing_audit.txt) use no operating receiver and access no network. The recorded run used Python 3.13.5. To reproduce, place [annotations.sqlite](https://huggingface.co/datasets/parsimo2010/cw-morse1/resolve/74b21bb270716bbc78659eb51fa16f8641a1962c/annotations.sqlite) and the four `exp4_{r,omega}_{main,qrqcw}.npy` files from the pinned TEMPO analysis directory in a temporary input directory according to their terms. Keep the SQLite file separate from any real evaluation environment. With the two paths set, from this directory run

```sh
python3 -B timing_audit.py "$INPUT/annotations.sqlite" "$INPUT"
```

Use assertions enabled. Check the input hashes in the output. Quantiles interpolate at zero-based rank p(n−1). The script rejects a different SQLite release and expects the specific little-endian float64 vectors in the cited TEMPO version. No input copies are required in this research tree. Reproducing the calculations checks the arithmetic on these files. Independent annotation and signal-quality checks require additional evidence.

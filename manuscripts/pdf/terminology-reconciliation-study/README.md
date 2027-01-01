# Terminology reconciliation manuscript

Read [the PDF article](terminology-reconciliation-study.pdf) or the [HTML rendition](article.html).

The [main-chat transcript](main-chat-transcript.md) records the collaboration through the November 2026 export request. Its original cutoff predates the Astra-6.3 run.

The article evaluates six revisions of the Matrix Modem brief against the instruction to reconcile terminology, preserve human-readable style and minimize editing. Its central question is whether each change was appropriate. The audit distinguishes necessary quantity repairs, unnecessary substitutions, changes to the author's guidance and legitimate additional corrections. High reasoning effort was requested for one run per model.

## Sources and evidence

`manuscript.py` contains the editable prose, captions and tables. Section 2 quotes the three-paragraph editing prompt verbatim. The cross-model analysis pairs observed choices with plausible decision criteria, rival explanations and discriminating tests. `render_article.py` renders the PDF, HTML and two conceptual vector illustrations. `figures/` supplies the PDF and SVG versions of those illustrations.

The two parts of the evidence cover all 44 changed lines. Each row pairs the original and revised passage with a judgment under the [same rubric](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/alignment-method.md).

| Collection | Revisions | Audit | Measurements and provenance |
| --- | --- | --- | --- |
| 28 November 2026 | [Five original patches](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/patches/) | [36 passages](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/alignment-audit.csv) | [Counts](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/measurements.json) and [run records](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/provenance.json) |
| 1 January 2027 | [Astra-6.3 patch](supplement/Astra-6.3.patch) | [8 passages](supplement/alignment-audit.csv) | [Counts and run record](supplement/provenance.json) |

Section 3 presents selected original and revised excerpts side by side. Word-level differences use rust strikeout for removed wording and teal underlining for additions, so the distinctions remain visible in grayscale. Identical excerpts share a row. The source validates every quotation as an exact contiguous substring of its audit record and derives each side's omission marks independently. The renderer verifies that removing highlight markup recovers the selected text. Captions distinguish textual differences from judgments about appropriateness. The selection includes shared repairs, lost specificity, optional elaboration, and the legitimate addressing correction in the more extensive revisions.

The manuscript includes cited explanatory hypotheses, a task-conditioned model of customer loss, and a proposed evaluation design for frontier labs. Its resource discussion distinguishes model capacity, relevant training, inference verification, and context use. Published results and proposed transfers to editing are identified separately. The extensive case motivates testing improvements on matched simpler tasks. The observed outputs do not establish hidden model training causes, sizes, or general reliability.

The [research corpus](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/README.md) preserves both source snapshots from revision `31981c225e62e19e80b8bb227a4e2b067d5ed789`, the original request and the [replay template](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/replay-message.template.txt). Astra-6.3 received the same template with its label substituted into the output path. Its fresh context excluded the other drafts, prior chat and author feedback. The supplement preserves its patch separately so the five original run records remain intact.

## Review of the six drafts

The original assessment followed the author's clarification of the minimal-edit instruction. The rubric was already available when Astra-6.3 was assessed. Two fresh AI reviewers each saw the original brief, specification, all six hash-checked drafts, original editing request and the author's examples concerning Shift, spacing and tone rate. The manuscript, model identities, previous assessments and author's tentative ordering were withheld. The coordinator knew the mapping. The [first round](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/alignment-method.md#additional-reviews) covered only the original five drafts.

| Anonymous label | A | B | C | D | E | F |
| --- | --- | --- | --- | --- | --- | --- |
| Model | Sol-6.1 | Sol-6.2 | Astra-6.3 | Astra-6.2 | Terra-6.1 | Astra-6 |

Both six-way reviews returned `F > A ≈ E > C > D > B`. Both valued C's two-rate example and retention of the channel comparisons. Both weighed E's restraint against A's preservation of specific guidance. E rises if preserving untouched passages dominates. C rises if a self-contained explanation is valued more highly, and D gains if the key/address distinction is required. Both reviews used the same label mapping and instructions. Their agreement provides no estimate of human preference or statistical independence.

Astra-6.2 and Astra-6.3 both edited lines 5, 93, 101, 109, 113, 176, 177 and 185. Astra-6.3 deleted 63 word tokens and inserted 138. The resulting 1,991 tokens include a two-cell example at line 113. Astra-6.2 puts that example at line 185 in place of the original channel advice. This difference in placement helps explain why a larger net addition can preserve more of the author's meaning.

Retain the manuscript sources, rendered article, figures, and compact corpus as research material supporting these claims. Temporary page previews serve layout verification and can be removed after visual checks pass. Later corrections should preserve the original revision evidence.

## Reproduction

Verification requires Python 3.10 or later and Git. The renderer also uses ReportLab and the Liberation Serif/Sans fonts. Run both commands from the repository root.

```sh
python3 manuscripts/pdf/terminology-reconciliation-study/verify_study.py
python3 manuscripts/pdf/terminology-reconciliation-study/render_article.py
```

The verifier uses the archived `measure.py` tokenizer and alignment functions. It checks input and replay hashes, applies each patch to a temporary copy of the brief, verifies output hashes and measurements and compares every changed line to the two audits. Importing the manuscript also checks the excerpt boundaries. Reproduction needs neither repository history nor temporary model outputs. The renderer identifies its font paths in source.

The six observations describe this case. There are no repeated generations, human comprehension measurements, verified backend telemetry or model cost measurements. Collection dates differed, and service conditions were uncontrolled. The [reassessment record](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/alignment-method.md) preserves the provenance of the first five judgments and the earlier literature connections.

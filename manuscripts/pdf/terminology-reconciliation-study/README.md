# Terminology reconciliation manuscript

Read [the PDF article](terminology-reconciliation-study.pdf) or the [HTML rendition](article.html).

The [main-chat transcript](main-chat-transcript.md) preserves the user prompts and main assistant replies that shaped the study, with progress updates in collapsible sections.

The article evaluates five revisions of the Matrix Modem brief against the original instruction to reconcile terminology, preserve human-readable style, and minimize editing. Its central question is whether each change was appropriate. It identifies necessary quantity repairs, unnecessary substitutions, changed authorial guidance, and legitimate additional corrections. The qualified ordering and its sensitivity are supported by a complete passage audit. Each requested model route contributed one output at high reasoning effort. The evaluation was developed after generation and refined after the author's clarification.

## Sources and evidence

`manuscript.py` contains the editable prose, captions, and tables. The original three-paragraph editing prompt is quoted verbatim in section 2. The cross-model analysis pairs observed choices with plausible decision criteria, rival explanations and discriminating tests. The complete [alignment audit](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/alignment-audit.csv) remains available as supporting evidence. Descriptive counts remain in the retained [measurements](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/measurements.json). `render_article.py` renders the PDF, HTML, and two conceptual vector illustrations. `figures/` supplies the PDF and SVG versions of those illustrations.

Section 3 presents selected original and revised excerpts side by side. Word-level differences use rust strikeout for removed wording and teal underlining for additions, so the distinctions remain visible in grayscale. Identical excerpts share a row. The source validates every quotation as an exact contiguous substring of its audit record and derives each side's omission marks independently. The renderer verifies that removing highlight markup recovers the selected text. Captions distinguish textual differences from judgments about appropriateness. The selection includes shared repairs, lost specificity, optional elaboration, and the legitimate addressing correction in the more extensive revisions.

The manuscript includes cited explanatory hypotheses, a task-conditioned model of customer loss, and a proposed evaluation design for frontier labs. Its resource discussion distinguishes model capacity, relevant training, inference verification, and context use. Published results and proposed transfers to editing are identified separately. The extensive case motivates testing improvements on matched simpler tasks. The observed outputs do not establish hidden model training causes, sizes, or general reliability.

The [research corpus](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/README.md) retains the two source snapshots, the original request, the replay wrapper, and five exact output patches with hashes. The sources come from revision `31981c225e62e19e80b8bb227a4e2b067d5ed789`. The corpus can reconstruct the outputs and measurements without the original temporary comparison directory or repository history.

Retain the manuscript sources, rendered article, figures, and compact corpus as research material supporting these claims. Temporary page previews serve layout verification and can be removed after visual checks pass. Later corrections should preserve the original revision evidence.

## Reproduction

The measurements require Python 3 and Git. The article renderer additionally uses ReportLab and the Liberation Serif/Sans fonts. From the repository root run the following commands with a Python environment containing those dependencies.

```sh
python3 _ref/algorithms-matrixModem/terminology-reconciliation-study/measure.py
python3 manuscripts/pdf/terminology-reconciliation-study/render_article.py
```

The tested rendering environment uses the bundled Python executable at `/home/user/.cache/codex-runtimes/codex-primary-runtime/dependencies/python/bin/python3`. The renderer identifies its font paths in source. These commands operate on the document corpus and local article artifacts.

The five observations describe this case. There are no repeated generations, human comprehension measurements, verified backend telemetry, or model cost measurements. The article distinguishes requested model routes from observed document changes and explains the omitted earlier conversational context. The [reassessment record](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/alignment-method.md) identifies the earlier article revision and retains the earlier literature connections while explaining the changed evaluation premise.

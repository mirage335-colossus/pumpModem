# Terminology reconciliation manuscript

Read [the PDF article](terminology-reconciliation-study.pdf) or the [HTML rendition](article.html).

The article presents an exploratory empirical software-engineering case study of five independently requested revisions of the Matrix Modem brief. It examines shared terminology corrections, nested edit locations, explanatory choices, and residual ambiguities. Each requested model route contributed one output at high reasoning effort. The analysis was developed after generation.

## Sources and evidence

`manuscript.py` contains the editable prose, captions, and tables. Its quantitative table reads the retained [measurements](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/measurements.json). `render_article.py` renders the PDF, HTML, and two vector illustrations. `figures/` supplies the PDF and SVG versions of those illustrations.

The [research corpus](../../../_ref/algorithms-matrixModem/terminology-reconciliation-study/README.md) retains the two source snapshots, the original request, the replay wrapper, and five exact output patches with hashes. The sources come from revision `31981c225e62e19e80b8bb227a4e2b067d5ed789`. The corpus can reconstruct the outputs and measurements without the original temporary comparison directory or repository history.

Retain the manuscript sources, rendered article, figures, and compact corpus as research material supporting these claims. Temporary page previews serve layout verification and can be removed after visual checks pass. Later corrections should preserve the original revision evidence.

## Reproduction

The measurements require Python 3 and Git. The article renderer additionally uses ReportLab and the Liberation Serif/Sans fonts. From the repository root run the following commands with a Python environment containing those dependencies.

```sh
python3 _ref/algorithms-matrixModem/terminology-reconciliation-study/measure.py
python3 manuscripts/pdf/terminology-reconciliation-study/render_article.py
```

The tested rendering environment uses the bundled Python executable at `/home/user/.cache/codex-runtimes/codex-primary-runtime/dependencies/python/bin/python3`. The renderer identifies its font paths in source. These commands operate on the document corpus and local article artifacts.

The five observations describe this case. There are no repeated generations, human comprehension measurements, verified backend telemetry, or model cost measurements. The article distinguishes requested model routes from observed document changes and explains the omitted earlier conversational context.

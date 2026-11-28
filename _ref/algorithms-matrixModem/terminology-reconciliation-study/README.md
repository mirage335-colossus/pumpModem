# Terminology reconciliation study corpus

This corpus supports the [Matrix Modem terminology reconciliation manuscript](../../../manuscripts/pdf/terminology-reconciliation-study/terminology-reconciliation-study.pdf). It preserves the precise texts needed to inspect the five revisions, audit the manuscript's editorial classifications and reproduce its descriptive measurements.

The original request asked for minimal edits to the human-written `matrixModem.md` brief to reconcile its terminology with `matrixModem-FSK.md`. One fresh run was requested from each of five model routes at high reasoning effort on 28 November 2026. The two inputs come from Git revision `31981c225e62e19e80b8bb227a4e2b067d5ed789`. Earlier conversation history and the prior reconciliation were omitted from the replay.

## Files and provenance

- `inputs/` contains byte-exact brief and specification snapshots from that revision.
- `patches/` contains the five original comparison patches. Each reconstructs its model's full brief from the bundled baseline.
- `original-request.txt` preserves the source chat's three-paragraph request, including its backslash line continuations.
- `replay-message.template.txt` preserves the common replay message with the model label parameterized in the output filename. The recorded replay removed the request's backslash line continuations and retained its wording and paragraph order.
- `provenance.json` records source Git blob identifiers, SHA-256 hashes, requested model routes and reasoning settings, source-chat identifiers and limits of the available execution record.
- `measure.py` reconstructs the outputs, verifies their hashes and writes `measurements.json`.
- `alignment-audit.csv` evaluates all 36 changed lines against the minimal-edit request, preserving exact original/revised passages and the reason for each judgment.
- `alignment-method.md` records the author's later clarification, the corrected evaluation framework, two additional reviews with identities withheld, and the sensitivity of the resulting output ordering.

The snapshots retain original Markdown link strings. Their original location was `_appraisal/` at the pinned repository revision. Relative links in the frozen `inputs/` directory therefore require that original path context. The measurement reports preservation of link destinations. It does not claim that those relative links resolve from the snapshot directory.

The accepted spawn calls establish the requested model routes and settings. Separate backend telemetry, seed and sampling parameters are unavailable. The full platform instruction stack and actual supporting-file reads are outside this corpus. The template records the explicit common instructions and permitted input scope. One output per route is retained, and the manuscript's analysis was developed after generation. The later prompt-alignment reassessment changes the evaluation of these fixed artifacts. It adds no new generation samples.

## Reproduction

Run from any working directory with Python 3 and the Git command-line executable installed.

```sh
python3 /path/to/terminology-reconciliation-study/measure.py
```

The script uses only the Python standard library and `git apply`. It reconstructs each brief in a temporary directory, checks whitespace and verifies SHA-256 against the preserved output hash. It requires neither a Git object database nor the original `local-evidence/` directory. The temporary reconstructed files are removed on exit. The bundled patches can also be applied to a copy of `inputs/matrixModem.md` placed at `_appraisal/matrixModem.md` beneath an otherwise empty directory.

Word counts use the documented Unicode regular expression in the script and JSON. Word deletions and insertions use `difflib.SequenceMatcher` with `autojunk=False`. This alignment is algorithm-dependent and does not guarantee a minimum edit distance. Physical-line counts include blank lines, and each revised brief preserves 212 original line positions. The five changed-line sets are reported explicitly, together with their strict subset relationships. These are descriptive measurements of text changes.

## Retention

These inputs, patches and reproduction files are research material under the project's research-material contract. Exact revision wording is indispensable to the current manuscript's claims about editorial choices. Retain this compact corpus with the manuscript. Any later correction should preserve its original evidence and identify the affected measurements. Temporary render previews and unrelated campaign data are outside this corpus.

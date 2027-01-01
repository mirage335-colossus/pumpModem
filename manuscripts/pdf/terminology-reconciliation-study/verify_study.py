"""Check all six patches, measurements, audit passages and manuscript excerpts."""

from hashlib import sha256
import json
from pathlib import Path
import runpy
import subprocess
from tempfile import TemporaryDirectory

from manuscript import AUDIT, CORPUS, MODELS, SUPPLEMENT


def verify():
    # Use the archived tokenizer and alignment algorithm without writing to the archive.
    measure = runpy.run_path(str(CORPUS / "measure.py"))
    verified_bytes = measure["verified_bytes"]
    original = json.loads((CORPUS / "provenance.json").read_text())
    extra = json.loads((SUPPLEMENT / "provenance.json").read_text())
    if extra["source_revision"] != original["source_revision"]:
        raise ValueError("The runs do not share a source revision")
    inputs = {s["repository_path"]: verified_bytes(CORPUS / s["corpus_path"], s["sha256"])
              for s in original["inputs"]}
    baseline = inputs["_appraisal/matrixModem.md"]
    request = original["request"]
    verified_bytes(CORPUS / request["original_path"], request["original_sha256"])
    template = verified_bytes(CORPUS / request["replay_template_path"],
                              request["replay_template_sha256"]).decode()
    archived = json.loads((CORPUS / "measurements.json").read_text())["runs"]
    metrics = {r["model_label"]: r for r in archived}
    metrics[extra["model_label"]] = extra["measurements"]
    runs = [(CORPUS, r) for r in original["runs"]] + [(SUPPLEMENT, extra)]
    if sorted(r["model_label"] for _, r in runs) != sorted(MODELS):
        raise ValueError("The manuscript and provenance list different models")

    passages = {}
    with TemporaryDirectory() as work:
        target = Path(work) / "_appraisal/matrixModem.md"
        target.parent.mkdir()
        for directory, run in runs:
            model = run["model_label"]
            message = template.format(model_label=model).encode()
            if sha256(message).hexdigest() != run["replay_message_sha256"]:
                raise ValueError(f"Replay template mismatch for {model}")
            patch = verified_bytes(directory / run["patch_path"], run["patch_sha256"])
            target.write_bytes(baseline)
            subprocess.run(["git", "apply", "--whitespace=error"], input=patch,
                           cwd=work, check=True)
            revised = verified_bytes(target, run["output_sha256"])
            changes = measure["describe_changes"](baseline.decode(), revised.decode())
            if len(revised) != run["output_bytes"] or any(
                metrics[model][k] != v for k, v in changes.items()
            ):
                raise ValueError(f"Measurements disagree for {model}")
            # The line-based audit assumes the same physical line positions.
            for n, pair in enumerate(zip(baseline.decode().splitlines(),
                                         revised.decode().splitlines(), strict=True), 1):
                if pair[0] != pair[1]:
                    passages[model, n] = pair
            print(f"{model:<10} {changes['edited_original_line_count']:2} lines  "
                  f"-{changes['word_tokens_deleted']} +{changes['word_tokens_inserted']} word tokens")
    audited = {key: (row["original"], row["revised"]) for key, row in AUDIT.items()}
    if passages != audited:
        raise ValueError("Audit rows do not match the reconstructed revisions")
    print(f"Verified {len(runs)} outputs and {len(passages)} changed passages.")


if __name__ == "__main__":
    verify()

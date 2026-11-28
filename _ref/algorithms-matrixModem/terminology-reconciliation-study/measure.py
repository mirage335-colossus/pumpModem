#!/usr/bin/env python3
"""Reconstruct the five study revisions and measure their textual changes.

Uses the Python standard library and the Git command-line patch applicator.
The bundled inputs and patches suffice. No repository history is required.
"""

from difflib import SequenceMatcher
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory


HERE = Path(__file__).resolve().parent
WORD_PATTERN = r"\w+(?:['’\-]\w+)*"
LINK_PATTERN = r"\]\(([^)]+)\)"


def verified_bytes(path, expected_hash):
    data = path.read_bytes()
    if sha256(data).hexdigest() != expected_hash:
        raise ValueError(f"SHA-256 mismatch for {path}")
    return data


def describe_changes(original, revised):
    original_lines = original.splitlines(keepends=True)
    revised_lines = revised.splitlines(keepends=True)
    edited_original_lines = []
    added_revised_lines = []
    unchanged_lines = 0
    for operation, old_start, old_end, new_start, new_end in SequenceMatcher(
        None, original_lines, revised_lines, autojunk=False
    ).get_opcodes():
        if operation == "equal":
            unchanged_lines += old_end - old_start
        else:
            edited_original_lines.extend(range(old_start + 1, old_end + 1))
            added_revised_lines.extend(range(new_start + 1, new_end + 1))

    original_words = re.findall(WORD_PATTERN, original)
    revised_words = re.findall(WORD_PATTERN, revised)
    words_inserted = 0
    words_deleted = 0
    for operation, old_start, old_end, new_start, new_end in SequenceMatcher(
        None, original_words, revised_words, autojunk=False
    ).get_opcodes():
        if operation != "equal":
            words_deleted += old_end - old_start
            words_inserted += new_end - new_start

    original_blanks = [number for number, line in enumerate(original_lines, 1) if not line.strip()]
    revised_blanks = [number for number, line in enumerate(revised_lines, 1) if not line.strip()]
    original_links = re.findall(LINK_PATTERN, original)
    revised_links = re.findall(LINK_PATTERN, revised)
    return {
        "original_line_count": len(original_lines),
        "revised_line_count": len(revised_lines),
        "edited_original_line_count": len(edited_original_lines),
        "edited_original_lines": edited_original_lines,
        "added_or_replacement_revised_lines": added_revised_lines,
        "unchanged_original_line_count": unchanged_lines,
        "unchanged_original_line_fraction": unchanged_lines / len(original_lines),
        "original_word_tokens": len(original_words),
        "revised_word_tokens": len(revised_words),
        "word_tokens_deleted": words_deleted,
        "word_tokens_inserted": words_inserted,
        "net_word_token_change": len(revised_words) - len(original_words),
        "blank_line_positions_preserved": original_blanks == revised_blanks,
        "original_markdown_link_targets": original_links,
        "markdown_link_targets_preserved": original_links == revised_links,
        "final_newline_preserved": original.endswith("\n") == revised.endswith("\n"),
    }


def main():
    provenance = json.loads((HERE / "provenance.json").read_text())
    source_data = {}
    for source in provenance["inputs"]:
        source_data[source["repository_path"]] = verified_bytes(
            HERE / source["corpus_path"], source["sha256"]
        )
    request = provenance["request"]
    verified_bytes(HERE / request["original_path"], request["original_sha256"])
    replay_template = verified_bytes(
        HERE / request["replay_template_path"], request["replay_template_sha256"]
    ).decode()
    original = source_data["_appraisal/matrixModem.md"]
    runs = []
    with TemporaryDirectory(prefix="matrixmodem-terminology-") as temporary:
        scratch = Path(temporary)
        target = scratch / "_appraisal" / "matrixModem.md"
        target.parent.mkdir()
        for run in provenance["runs"]:
            patch_path = HERE / run["patch_path"]
            verified_bytes(patch_path, run["patch_sha256"])
            message = replay_template.format(model_label=run["model_label"]).encode()
            if sha256(message).hexdigest() != run["replay_message_sha256"]:
                raise ValueError(f"Replay prompt mismatch for {run['model_label']}")
            target.write_bytes(original)
            subprocess.run(
                ["git", "apply", "--check", "--whitespace=error", str(patch_path)],
                cwd=scratch, check=True, capture_output=True,
            )
            subprocess.run(
                ["git", "apply", "--whitespace=error", str(patch_path)],
                cwd=scratch, check=True, capture_output=True,
            )
            revised = verified_bytes(target, run["output_sha256"])
            if len(revised) != run["output_bytes"]:
                raise ValueError(f"Output length mismatch for {run['model_label']}")
            metrics = describe_changes(original.decode(), revised.decode())
            runs.append({"model_label": run["model_label"], "output_sha256": run["output_sha256"], **metrics})

    edited_sets = {run["model_label"]: set(run["edited_original_lines"]) for run in runs}
    subset_pairs = [
        {"subset": first, "superset": second}
        for first, first_lines in edited_sets.items()
        for second, second_lines in edited_sets.items()
        if first != second and first_lines < second_lines
    ]
    measures = {
        "schema_version": 1,
        "source_revision": provenance["source_revision"],
        "definitions": {
            "line_alignment": "difflib.SequenceMatcher on splitlines(keepends=True), autojunk=False. Line numbers are one-based original-source coordinates. Insert-only changes have no original line.",
            "word_tokens": f"Python re.findall({WORD_PATTERN!r}, text), Unicode-aware and case-sensitive. Tokens include numbers and identifiers. Punctuation is excluded except internal apostrophes and hyphens. This is a descriptive tokenizer, not a linguistic word count.",
            "word_changes": "difflib.SequenceMatcher on the defined word tokens with autojunk=False. Replacements count as deletions plus insertions. Counts depend on this alignment and are not guaranteed minimum edit distances.",
            "unchanged_line_fraction": "Unchanged matched original physical lines divided by the original line count, including blank lines.",
            "links": "The preserved Markdown link destinations are checked for exact sequence equality. Relative targets retain their original repository-path context; this script does not resolve links inside frozen snapshots.",
            "interpretation": "Measures describe text extent and preservation. They are not quality, correctness, readability, cost or model-performance scores.",
        },
        "shared_edited_original_lines": sorted(set.intersection(*edited_sets.values())),
        "strict_subset_pairs_of_edited_original_lines": subset_pairs,
        "runs": runs,
    }
    (HERE / "measurements.json").write_text(json.dumps(measures, ensure_ascii=False, indent=2) + "\n")
    print("Model       Edited lines    Words before/after    Deleted/inserted")
    for run in runs:
        print(
            f"{run['model_label']:<11} {run['edited_original_line_count']:>5}"
            f"             {run['original_word_tokens']}/{run['revised_word_tokens']}"
            f"              {run['word_tokens_deleted']}/{run['word_tokens_inserted']}"
        )
    print("Verified all corpus hashes, replay prompts and exact output reconstructions.")
    print("Wrote measurements.json.")


if __name__ == "__main__":
    main()

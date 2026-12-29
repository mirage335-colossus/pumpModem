#!/usr/bin/env python3
"""Recover the original TO-108 day-pass inputs into a new empty directory."""
from __future__ import annotations

import argparse
import csv
import hashlib
from pathlib import Path
import stat
import tempfile

HEADER = ("original_path", "stored_path", "bytes", "sha256",
          "method", "sources_in_order")


def safe_relative(name: str) -> Path:
    path = Path(name)
    if (not name or path.is_absolute() or ".." in path.parts or
            "\\" in name or ":" in name):
        raise ValueError(f"Unsafe archive path: {name!r}")
    return path


def source_blocks(archive: Path, row: dict[str, str]):
    names = row["sources_in_order"].split()
    files = [archive / safe_relative(name) for name in names]
    for path in files:
        resolved = path.resolve(strict=True)
        if archive.resolve() not in resolved.parents or not stat.S_ISREG(path.lstat().st_mode):
            raise ValueError(f"Invalid archive source: {path}")
    method = row["method"]
    if method == "copy" and len(files) == 1:
        paths = files
    elif method == "concat" and len(files) > 1:
        paths = files
    else:
        raise ValueError(f"Invalid restore method or part count for {row['original_path']}")
    for path in paths:
        with path.open("rb") as stream:
            while block := stream.read(1024 * 1024):
                yield block


def recover(archive: Path, destination: Path) -> None:
    archive = archive.resolve(strict=True)
    if destination.exists():
        raise ValueError(f"Restore directory already exists: {destination}")
    with (archive / "inventory.tsv").open(encoding="utf-8", newline="") as stream:
        reader = csv.DictReader(stream, delimiter="\t")
        if reader.fieldnames != list(HEADER):
            raise ValueError("Unexpected inventory columns")
        rows = list(reader)
    if not rows or len({row["original_path"] for row in rows}) != len(rows):
        raise ValueError("Missing or duplicate inventory entries")
    field_hashes = {}
    with (archive / "captures.sha256").open(encoding="ascii") as stream:
        for line in stream:
            digest, name = line.rstrip("\n").split("  ", 1)
            if name in field_hashes:
                raise ValueError(f"Duplicate original checksum: {name}")
            field_hashes[name] = digest
    destination.mkdir(parents=True, exist_ok=False)
    total = 0
    actual = {}
    for row in rows:
        name = row["original_path"]
        target = destination / safe_relative(name)
        target.parent.mkdir(parents=True, exist_ok=True)
        digest = hashlib.sha256()
        with target.open("xb") as output:
            for block in source_blocks(archive, row):
                digest.update(block)
                output.write(block)
            size = output.tell()
        value = digest.hexdigest()
        if size != int(row["bytes"]) or value != row["sha256"]:
            raise ValueError(f"Length or checksum mismatch for {name}")
        actual[name] = value
        total += size
    if set(actual) != set(field_hashes):
        raise ValueError("The original checksum list and inventory cover different files")
    for name, value in actual.items():
        if field_hashes[name] != value:
            raise ValueError(f"Original field checksum mismatch: {name}")
    with (destination / "captures.sha256").open("xb") as receipt:
        receipt.write((archive / "captures.sha256").read_bytes())
    print(f"Restored {len(rows)} originals ({total:,} bytes); all archive and source hashes match.")


def self_test() -> None:
    with tempfile.TemporaryDirectory(prefix="to108-restore-selftest-") as tmp:
        root = Path(tmp)
        archive = root / "archive"
        archive.mkdir()
        pieces = (b"abc", b"defgh")
        digests = []
        stored = []
        for i, piece in enumerate(pieces, 1):
            path = archive / f"stream.part{i:02d}"
            path.write_bytes(piece)
            stored.append(path.name)
        expected = b"".join(pieces)
        digest = hashlib.sha256(expected).hexdigest()
        with (archive / "inventory.tsv").open("w", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=HEADER, delimiter="\t",
                                    lineterminator="\n")
            writer.writeheader()
            writer.writerow({
                "original_path": "stream.bin", "stored_path": stored[0],
                "bytes": str(len(expected)), "sha256": digest,
                "method": "concat", "sources_in_order": " ".join(stored),
            })
        (archive / "captures.sha256").write_text(
            f"{digest}  stream.bin\n", encoding="ascii")
        recover(archive, root / "recovered")
        if (root / "recovered/stream.bin").read_bytes() != expected:
            raise AssertionError("Concatenated restore changed bytes")
        print("Concatenation self-test passed.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", nargs="?", type=Path,
                        help="completed, hash-checked research archive")
    parser.add_argument("destination", nargs="?", type=Path,
                        help="new, non-existent restore directory")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    try:
        if args.self_test:
            self_test()
        elif args.archive is not None and args.destination is not None:
            recover(args.archive, args.destination)
        else:
            parser.error("provide ARCHIVE DESTINATION or --self-test")
    except (OSError, ValueError) as error:
        parser.exit(1, f"Restore failed: {error}\n")

#!/usr/bin/env python3
"""Pack a completed TO-108 day-pass capture into a new research directory."""
from __future__ import annotations

import argparse
import csv
import hashlib
import os
import stat
from pathlib import Path

REQUIRED_CHANNELS = {
    "FW-wide": ".s16", "FW-low": ".s16", "FW-high": ".s16",
    "FW-bottom": ".s16", "NM-wide": ".adpcm", "NM-beacon": ".adpcm",
    "NTX-wide": ".adpcm",
}
OPTIONAL_CHANNELS = {
    "NTX-a": ".adpcm", "NTX-b": ".adpcm", "NTX-c": ".adpcm",
    "NTX-d": ".adpcm", "FW-e": ".s16",
}
OPTIONAL_MONITORS = ("NM-high",)
CORE = (
    "AMSAT-GP.kvn", "geometry.txt", "forecast.txt", "plan.txt",
    "prepared.txt", "tracking.tsv", "reference.tsv", "timeline.tsv",
    "ab3pi-data.s16", "station-live.log", "unkeyed.log",
    "preflight-serial.log", "preflight.sha256",
)
ORBITS = ("CP", "FW", "NM", "NTX", "WV", "NY")
BANK = ("LOW", "HIGH", "CENTER", "MATRIX")
SURVEY_FILES = ("grid-plan.txt", "grid-timeline.tsv", "grid-test.log",
                "grid.sha256", "grid-live.log")
PART_LIMIT = 47 * 1024 * 1024
HEADER = ("original_path", "stored_path", "bytes", "sha256",
          "method", "sources_in_order")


def safe_regular(path: Path) -> None:
    info = path.lstat()
    if not stat.S_ISREG(info.st_mode):
        raise ValueError(f"Expected a regular input file: {path}")
    if not os.access(path, os.R_OK):
        raise ValueError(f"Input is not readable: {path}")


def digest_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def stable_copy(source: Path, target: Path) -> tuple[int, str]:
    safe_regular(source)
    before = source.stat()
    digest = hashlib.sha256()
    target.parent.mkdir(parents=True, exist_ok=True)
    with source.open("rb") as inp, target.open("xb") as out:
        for block in iter(lambda: inp.read(1024 * 1024), b""):
            digest.update(block)
            out.write(block)
    after = source.stat()
    if (before.st_size, before.st_mtime_ns, before.st_ino) != (
            after.st_size, after.st_mtime_ns, after.st_ino):
        raise ValueError(f"Input changed while being copied: {source}")
    if target.stat().st_size != before.st_size:
        raise ValueError(f"Short archive copy: {source}")
    return before.st_size, digest.hexdigest()


def sources_for(source: Path, destination: Path,
                stored_root: Path) -> tuple[str, list[str], str]:
    size = source.stat().st_size
    if size <= PART_LIMIT:
        name = stored_root / source.name
        return "copy", [name.as_posix()], name.as_posix()

    suffix = source.suffix
    alignment = 2 if suffix == ".s16" else (1009 if suffix == ".adpcm" else 2053 if suffix == ".fft" else 1)
    part_size = (PART_LIMIT // alignment) * alignment
    outputs = []
    before = source.stat()
    total = 0
    digest = hashlib.sha256()
    with source.open("rb") as stream:
        index = 1
        while data := stream.read(part_size):
            name = stored_root / f"{source.name}.part{index:02d}"
            dst = destination / name
            dst.parent.mkdir(parents=True, exist_ok=True)
            with dst.open("xb") as out:
                out.write(data)
            digest.update(data)
            total += len(data)
            outputs.append(name.as_posix())
            index += 1
    after = source.stat()
    if (before.st_size, before.st_mtime_ns, before.st_ino) != (
            after.st_size, after.st_mtime_ns, after.st_ino):
        raise ValueError(f"Input changed while being split: {source}")
    if total != size:
        raise ValueError(f"Short archive split: {source}")
    if len(outputs) < 2:
        raise AssertionError("Large-file splitting did not split input")
    return "concat", outputs, digest.hexdigest()


def require_closed(source: Path) -> list[str]:
    for prefix in REQUIRED_CHANNELS:
        monitor = source / f"{prefix}.monitor"
        if not monitor.is_file():
            raise ValueError(f"Missing monitor log {monitor.name}")
        content = monitor.read_text(encoding="utf-8", errors="replace")
        if "capture-end" not in content or "closed " not in content:
            raise ValueError(f"Receiver has not logged a clean capture end: {monitor.name}")
        audio = source / f"{prefix}-1{REQUIRED_CHANNELS[prefix]}"
        packets = source / f"{prefix}-1.packets.tsv"
        frames = source / f"{prefix}-1.frames.tsv"
        meter = source / f"{prefix}-1.smeter.tsv"
        waterfall = source / f"{prefix}-1.fft"
        for path in (audio, packets, frames, meter, waterfall):
            safe_regular(path)
        if audio.stat().st_size == 0:
            raise ValueError(f"Empty audio stream {audio.name}")
        if not packets.stat().st_size or not frames.stat().st_size or not meter.stat().st_size:
            raise ValueError(f"Missing receiver sidecar content for {prefix}")
    return []


def pack(source: Path, destination: Path) -> None:
    source = source.resolve()
    if destination.exists():
        raise ValueError(f"Destination already exists: {destination}")
    require_closed(source)
    destination.mkdir(parents=True)
    rows: list[dict[str, str]] = []

    def add(original: Path, root: str) -> None:
        safe_regular(original)
        stored_root = Path(root)
        stored_dir = destination / stored_root
        stored_dir.mkdir(parents=True, exist_ok=True)
        size = original.stat().st_size
        if size <= PART_LIMIT:
            stored = stored_root / original.name
            copied_size, sha = stable_copy(original, destination / stored)
            method, pieces = "copy", [stored.as_posix()]
        else:
            method, pieces, sha = sources_for(original, destination, stored_root)
            copied_size = sum((destination / piece).stat().st_size for piece in pieces)
        if copied_size != size:
            raise ValueError(f"Length changed while packing {original.name}")
        rows.append({
            "original_path": original.relative_to(source).as_posix(),
            "stored_path": pieces[0],
            "bytes": str(size),
            "sha256": sha,
            "method": method,
            "sources_in_order": " ".join(pieces),
        })

    for name in CORE:
        path = source / name
        if name == "preflight-serial.log" and not path.exists():
            continue
        if name == "preflight.sha256":
            continue
        add(path, ".")
    reports = source / "amsat-reports.json"
    if reports.is_file():
        add(reports, ".")
    for name in ORBITS:
        add(source / f"{name}.orbit.tsv", "orbits")
    for prefix, extension in REQUIRED_CHANNELS.items():
        for suffix in (extension, ".packets.tsv", ".smeter.tsv", ".fft",
                       ".frames.tsv"):
            add(source / f"{prefix}-1{suffix}", "captures")
        add(source / f"{prefix}.monitor", "captures")
    for name in BANK:
        add(source / "bank" / f"{name}.s16", "station/bank")

    # Secondary channels are valuable when available. Keep failure monitors
    # even when their receiver never produced audio or its sidecars.
    for prefix, extension in OPTIONAL_CHANNELS.items():
        monitor = source / f"{prefix}.monitor"
        if monitor.is_file():
            add(monitor, "captures")
        for suffix in (extension, ".packets.tsv", ".smeter.tsv", ".fft",
                       ".frames.tsv"):
            path = source / f"{prefix}-1{suffix}"
            if path.is_file():
                add(path, "captures")
    for name in OPTIONAL_MONITORS:
        monitor = source / f"{name}.monitor"
        if monitor.is_file():
            add(monitor, "captures")

    for name in SURVEY_FILES:
        path = source / name
        if path.is_file():
            add(path, ".")
    survey = source / "survey"
    if survey.is_dir():
        for path in sorted(survey.iterdir()):
            if path.name.startswith("GRID-") and path.suffix == ".s16":
                if not path.stem.removeprefix("GRID-").isdigit():
                    raise ValueError(f"Unexpected survey filename: {path.name}")
                add(path, "station/survey")

    # Preserve the preflight receipt beside the hashed inputs for human review.
    add(source / "preflight.sha256", "station")

    manifest = destination / "inventory.tsv"
    with manifest.open("x", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=HEADER, delimiter="\t",
                                lineterminator="\n")
        writer.writeheader()
        writer.writerows(sorted(rows, key=lambda row: row["original_path"]))
    with (destination / "captures.sha256").open("x", encoding="ascii") as stream:
        for row in sorted(rows, key=lambda row: row["original_path"]):
            stream.write(f'{row["sha256"]}  {row["original_path"]}\n')
    print(f"Packed {len(rows)} files into {destination}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="closed capture directory")
    parser.add_argument("destination", type=Path, help="new archive directory")
    args = parser.parse_args()
    try:
        pack(args.source, args.destination)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Pack failed: {error}\n")

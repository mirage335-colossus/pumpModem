"""Recover the 29 December 2026 TO-108 inputs in a new directory, offline."""
import argparse
import csv
import hashlib
from pathlib import Path
import wave

ARCHIVE = Path(__file__).resolve().parents[2] / "measurements" / "to108-matrix-20261229"


def relative(name):
    path = Path(name)
    if not name or path.is_absolute() or ".." in path.parts or "\\" in name or ":" in name:
        raise ValueError(f"Unsafe manifest path {name!r}")
    return path


def blocks(row):
    names = row["sources_in_order"].split()
    files = [ARCHIVE / relative(name) for name in names]
    if any(p.is_symlink() or ARCHIVE not in p.resolve().parents for p in files):
        raise ValueError(f"Invalid source path in {names}")
    method = row["method"]
    if method == "wav-pcm-prefix":
        [source] = files
        with wave.open(str(source), "rb") as audio:
            if audio.getparams()[:3] != (1, 2, 48000) or audio.getcomptype() != "NONE":
                raise ValueError(f"Expected mono signed 16-bit 48 kHz PCM in {source}")
            yield audio.readframes(int(row["bytes"]) // 2)
    elif (method == "copy" and len(files) == 1) or (method == "concat" and len(files) > 1):
        for path in files:
            with path.open("rb") as src:
                while chunk := src.read(1024 * 1024):
                    yield chunk
    else:
        raise ValueError(f"Unknown method or source count for {row['restored_path']}")


def recover(destination):
    expected = {}
    for entry in (ARCHIVE / "captures.sha256").read_text(encoding="ascii").splitlines():
        checksum, name = entry.split("  ", 1)
        expected[name] = checksum
    if len(expected) != 80:
        raise ValueError("Expected the 80 original capture and waveform hashes")
    with (ARCHIVE / "inventory.tsv").open(encoding="utf-8", newline="") as f:
        rows = list(csv.DictReader(f, delimiter="\t"))
    if len(rows) != 131 or len({row["restored_path"] for row in rows}) != len(rows):
        raise ValueError("Incomplete or duplicate input inventory")
    destination.mkdir(parents=True, exist_ok=False)
    total = 0
    for row in rows:
        name = row["restored_path"]
        target = destination / relative(name)
        target.parent.mkdir(parents=True, exist_ok=True)
        digest = hashlib.sha256()
        with target.open("xb") as out:
            for block in blocks(row):
                digest.update(block)
                out.write(block)
            size = out.tell()
        if size != int(row["bytes"]) or digest.hexdigest() != row["sha256"]:
            raise ValueError(f"Length or digest mismatch for {name}")
        if name in expected and digest.hexdigest() != expected.pop(name):
            raise ValueError(f"Original field checksum mismatch for {name}")
        total += size
    if expected:
        raise ValueError(f"Missing original recordings or metadata: {sorted(expected)}")
    print(f"Restored and checked {len(rows)} files, {total:,} bytes, including all 80 field hashes.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, help="new, non-existent output directory")
    try:
        recover(parser.parse_args().destination)
    except (OSError, ValueError, EOFError, wave.Error) as exc:
        parser.exit(1, f"Restore failed. Do not use incomplete output. {exc}\n")

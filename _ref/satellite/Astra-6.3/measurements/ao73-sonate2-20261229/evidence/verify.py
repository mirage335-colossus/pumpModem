"""Offline archive check only. Restore all streams and repeat historical UTC projections."""
import csv
import hashlib
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

evidence = Path(__file__).resolve().parent
captures = evidence.parent / "captures"
ref = evidence.parents[4]
sonate = ref / "satellites/SONATE-2/20261229-1016"


def sha(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def restore(root):
    with (captures / "inventory.tsv").open() as stream:
        rows = list(csv.DictReader(stream, delimiter="\t"))
    assert len({r["stream"] for r in rows}) == len(rows) == 11
    for r in rows:
        raw = root / (r["stream"] + r["source_format"])
        parts = sorted(captures.glob(r["stored_audio"]))
        assert parts and raw.parent == root
        if r["source_format"] == ".s16":
            assert [p.suffix for p in parts] == [f".part-{i:02d}" for i in range(len(parts))]
            # Each stream is compressed before splitting, so read all parts in order.
            with raw.open("xb") as output, subprocess.Popen(
                ["zstd", "-dc"], stdin=subprocess.PIPE, stdout=output
            ) as process:
                with process.stdin as pipe:
                    for part in parts:
                        with part.open("rb") as source:
                            shutil.copyfileobj(source, pipe)
                if process.wait():
                    raise RuntimeError(f"decompression failed for {raw.name}")
        else:
            assert len(parts) == 1 and r["source_format"] == ".adpcm"
            shutil.copyfile(parts[0], raw)
        assert raw.stat().st_size == int(r["source_bytes"]) and sha(raw) == r["source_sha256"]
        packets = captures / r["packet_map"]
        assert (captures / r["smeter_map"]).is_file()
        with packets.open() as stream:
            packet_rows = list(csv.DictReader(stream, delimiter="\t"))
        assert len(packet_rows) == int(r["packet_rows"])
        assert int(packet_rows[-1]["byte_cursor"]) == raw.stat().st_size
        assert packet_rows[0]["arrival_unix_ms"] == r["first_arrival_unix_ms"]
        assert packet_rows[-1]["arrival_unix_ms"] == r["last_arrival_unix_ms"]
    # All nine original reference hashes, including cross-linked SONATE files.
    references = re.findall(r"^\| (\S+) \| `([0-9a-f]{64})` \|$",
                            (evidence.parent / "README.md").read_text(), re.M)
    assert len(references) == 9
    for name, digest in references:
        path = next(folder / name for folder in (root, evidence, sonate) if (folder / name).is_file())
        assert sha(path) == digest, name
    print("11 original recordings, associated packet counts and 9 original reference hashes verified.")


def project(root):
    code = root / "source"
    code.mkdir()
    header = root / "ao73-20261228-1000"
    header.mkdir()
    shutil.copyfile(ref / "satellites/AO-73/20261231-1107/pass/spectrum/audio.hpp", header / "audio.hpp")
    base = ref / "satellite/Astra-6.3/calculations/to108-20261229/offline/source/project.cpp"
    with (evidence / "dec29-projection.patch").open() as diff:
        subprocess.run(["patch", "-s", "--batch", "--fuzz=0", "-o", code / "project.cpp", base],
                       stdin=diff, check=True)
    assert sha(code / "project.cpp") == "566e0fc656a0f5c8e859efe000895fd2c5a5abf17fe7ce6dd12c3a42dababad3"
    subprocess.run(["g++", "-std=c++20", "-O2", "-ffp-contract=off", code / "project.cpp",
                    "-o", code / "project"], check=True)
    prefix = root / "prefix"
    prefix.mkdir()
    for path in [*captures.glob("*39444.orbit.tsv"), *captures.glob("*-AO-1.packets.tsv"),
                 *evidence.glob("*-AO.monitor")]:
        shutil.copyfile(path, prefix / path.name)
    clips = sorted(evidence.glob("search-*/*-2200.cf32"))
    assert len(clips) == 17
    for clip in clips:
        site = clip.name.split("-")[0]
        trace = (clip.parent / (site + ".log")).read_text().splitlines()
        count = int(re.search(r" packets=(\d+)", trace[0])[1])
        start = re.search(r"start=([0-9.]+)", trace[1])[1]
        with (prefix / f"{site}-AO-1.packets.tsv").open() as stream:
            rows = list(csv.DictReader(stream, delimiter="\t"))
        raw = root / (site + "-AO-1" + (".s16" if site == "FW" else ".adpcm"))
        # The last North Texas packet carried audio but had no command after the retune.
        # The historical three-field timing reader excluded it only from clock fitting.
        if count == len(rows) - 1 and not rows[-1]["commanded_dial_hz"]:
            count += 1
        size = int(rows[count-1]["byte_cursor"])
        with raw.open("rb") as data, (prefix / raw.name).open("wb") as destination:
            destination.write(data.read(size))
        seconds = "24" if clip.parent.name == "search-1798538035.200" else "28"
        run = subprocess.run([code / "project", prefix, site, start, seconds, root / site, "2200"],
                             text=True, capture_output=True, check=True)
        assert run.stdout.splitlines()[0] == trace[0], clip
        assert sha(root / clip.name) == sha(clip), clip
    print("17 projections including the truncated NTX interval reproduced from original packet prefixes.")


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        raise SystemExit("Use python3 -B verify.py SCRATCH_PARENT with assertions enabled")
    with tempfile.TemporaryDirectory(dir=sys.argv[1]) as folder:
        restore(Path(folder))
        project(Path(folder))

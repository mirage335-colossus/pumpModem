"""Offline replay of the December 31 SONATE-2 pass. Run after ./build.sh."""
import argparse
import hashlib
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile
import wave

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
STREAMS = ["FW2-SNif-1", "NTX3-SNif-1", "FW2-SNfm-1", "NTX3-SNfm-1"]
PATHS = [(name, "fm") for name in STREAMS] + [(name, "usb") for name in STREAMS[:2]]


def audio(name):
    return name + (".s16" if name.startswith("FW") else ".adpcm")


def verify(path, digest):
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f"SHA256 mismatch for {path}")


def compare(actual, expected):
    if actual.read_bytes() != expected.read_bytes():
        raise ValueError(f"Different results in {actual} and {expected}")


def compile_tools(sources, build, dest):
    # Obtain this checkout's own compiler, audio objects, static libraries
    # and system dependencies. Never execute shell text from a stored log.
    target = "test_tunnel_sonate_live"
    commands = subprocess.check_output(
        ["ninja", "-C", build, "-t", "commands", target], text=True)
    link = shlex.split(commands.splitlines()[-1].split("&&")[1])
    link = [arg for arg in link if not arg.startswith("-Wl,--dependency-file")]
    i = link.index("-o")
    if not link[i-1].endswith("/" + target + ".cpp.o") or link[i+1] != target:
        raise RuntimeError("Expected the standard Linux dev Ninja test link rule")
    for src in sources:
        src = HERE / src
        obj = dest / (src.stem + ".o")
        subprocess.run([link[0], "-std=c++20", "-O3", "-DNDEBUG",
                        *["-I" + str(ROOT / d) for d in ("include", "src", "tests", ".")],
                        "-c", src, "-o", obj], check=True)
        args = link.copy()
        args[i-1], args[i+1] = str(obj), str(dest / src.stem)
        subprocess.run(args, cwd=build, check=True)


def project(work, tools, out):
    out.mkdir(parents=True, exist_ok=False)
    for name in STREAMS:
        pcm = work / (name + ".f32")
        meta = work / (name + ".map.tsv")
        mode = name.split("-SN")[1][:2]
        subprocess.run([tools / "project", HERE / "remote" / audio(name),
                        HERE / "remote" / (name + ".packets.tsv"), mode, "1798714094",
                        "1798714478", pcm, meta, "0.18"], check=True)
        # The only differences between checkouts should be the absolute paths.
        def mapped(path):
            rows = dict(line.split("\t", 1) for line in path.read_text().splitlines())
            for field in ("source", "cursor_map"):
                rows[field] = Path(rows[field]).name
            return rows
        if mapped(meta) != mapped(HERE / "replay" / meta.name):
            raise ValueError(f"Changed sample clock or projection map for {name}")
        subprocess.run([tools / "listen", pcm, out / (name + ".wav"), mode], check=True)
    for line in (HERE / "replay/projected.sha256").read_text().splitlines():
        digest, name = line.split()
        verify(work / name, digest)
    # Byte slices only. The audio conversion above uses Data Pump's WAV writer.
    for name, offset, clip in [(STREAMS[0], 196, "FW-105130Z"),
                               (STREAMS[1], 248, "NTX-105222Z"),
                               (STREAMS[0], 272, "FW-105246Z")]:
        with wave.open(str(out / (name + ".wav"))) as src, wave.open(str(out / (clip + ".wav")), "wb") as dst:
            dst.setparams(src.getparams())
            src.setpos(offset * 12000)
            dst.writeframes(src.readframes(8 * 12000))
    for line in (HERE / "recordings.sha256").read_text().splitlines():
        digest, name = line.split()
        if name.startswith("audio/"):
            verify(out / Path(name).name, digest)
    print("All four projections, full WAVs and three clips match the original hashes.", flush=True)


def recordings(work, tools):
    for mode in ("blank", "prior", "isolated"):
        for shifted in (False, True):
            tag = "shifted" if shifted else "scheduled"
            for name, kind in PATHS:
                if kind == "usb":
                    program, src, folder = "replay_if", HERE / "remote" / audio(name), "ifgui"
                else:
                    program, src, folder = "replay", work / (name + ".f32"), "replay"
                suffix = ".control.log" if shifted else ".log"
                log = work.parent / folder / (name + suffix)
                if mode == "blank":
                    expected = HERE / folder / log.name
                else:
                    expected = log
                    log = work / (("single-" if mode == "isolated" else "") + f"{name}.{kind}.{tag}.log")
                    if mode == "isolated":
                        expected = HERE / "combine" / log.name
                with log.open("wb") as f:
                    subprocess.run([tools / program, src, work / (name + ".map.tsv"),
                                    *(["--control"] if shifted else [])],
                                   cwd=work, env=dict(os.environ, SONATE_REPLAY=mode), stdout=f, check=True)
                compare(log, expected)
                print(mode, log.name, "matched", flush=True)


def decisions(work, tools, full):
    if not full:
        for folder in ("replay", "ifgui"):
            for log in (HERE / folder).glob("*.log"):
                (work.parent / folder / log.name).symlink_to(log)
    for name in ["merge", "review", *(["timing", "audit-extra"] if full else [])]:
        log = work / (name + ".log")
        with log.open("wb") as f:
            subprocess.run([tools / name], cwd=work, stdout=f, check=True)
        compare(log, HERE / "combine" / log.name)
    subprocess.run([sys.executable, HERE / "combine/tables.py"], cwd=work, check=True)
    for path in sorted(work.glob("*.tsv")):
        if not path.name.endswith(".map.tsv"):
            compare(path, HERE / "combine" / path.name)
    print("Merged observations and verification match the retained results.", flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("mode", choices=["decisions", "audio", "full"], nargs="?", default="decisions")
    ap.add_argument("--wav-dir", type=Path, help="new directory to retain the seven listening copies")
    ap.add_argument("--build", type=Path, default=ROOT / "build/dev", help="existing Linux dev Ninja build")
    args = ap.parse_args()
    if args.wav_dir and args.mode == "decisions":
        ap.error("--wav-dir requires audio or full")
    for line in (HERE / "recordings.sha256").read_text().splitlines():
        digest, path = line.split()
        if path.startswith("remote/"):
            verify(HERE / path, digest)
    with tempfile.TemporaryDirectory(prefix="sonate-20261231-") as directory:
        base = Path(directory).resolve()
        for d in ["combine", "replay", "ifgui", "tools"]:
            (base / d).mkdir()
        (base / "station").symlink_to(HERE / "station", target_is_directory=True)
        work, tools = base / "combine", base / "tools"
        sources = []
        if args.mode != "decisions":
            sources += ["replay/project.cpp", "replay/listen.cpp"]
        if args.mode != "audio":
            sources += ["combine/merge.cpp", "combine/review.cpp"]
        if args.mode == "full":
            sources += ["replay/replay.cpp", "ifgui/replay_if.cpp", "combine/timing.cpp", "combine/audit-extra.cpp"]
        compile_tools(sources, args.build.resolve(), tools)
        if args.mode != "decisions":
            project(work, tools, args.wav_dir or base / "audio")
        if args.mode == "full":
            recordings(work, tools)
        if args.mode != "audio":
            decisions(work, tools, args.mode == "full")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Create a deterministic source archive for native modem workers.

The input set is intentionally allowlisted: native project sources and headers,
the CMake build description, Matrix probes and build helpers,
and the vendored libraries required by native CMake configuration.
CUDA and system build dependencies come from the remote build environment.
"""
from __future__ import annotations

import argparse
from contextlib import contextmanager
import gzip
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
import sys
import tarfile


_TOP_FILES = ("CMakeLists.txt", "CMakePresets.json", "LICENSE", "build.sh")
_NATIVE_SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx",
                    ".inc", ".inl", ".s", ".cu", ".cuh"}
_XZ_INVENTORY = "third_party/xz/UPSTREAM.sha256"
_VKFFT_INVENTORY = "third_party/vkfft/UPSTREAM.sha256"
_SIGNATURE_SOURCES = ("third_party/sqisign", "third_party/fast-signatures")
_FT_SOURCES = ("third_party/ft8_lib/ft8", "third_party/ft8_lib/fft")
_FT_METADATA = (
    "third_party/ft8_lib/LICENSE", "third_party/ft8_lib/README.datapump.md",
    "third_party/ft8_lib/fft/COPYING", "third_party/ft8_lib/fft/LICENSE",
)
_FT_BUILD_FILES = (
    *(f"third_party/ft8_lib/ft8/{name}" for name in (
        "constants.c", "constants.h", "crc.c", "crc.h", "debug.h", "decode.c", "decode.h",
        "encode.c", "encode.h", "ldpc.c", "ldpc.h", "message.c", "message.h", "text.c", "text.h")),
    *(f"third_party/ft8_lib/fft/{name}" for name in (
        "_kiss_fft_guts.h", "kiss_fft.c", "kiss_fft.h", "kiss_fftr.c", "kiss_fftr.h")),
)
_SGP4_FILES = (
    "third_party/sgp4/SGP4.cpp", "third_party/sgp4/SGP4.h",
    "third_party/sgp4/README.md", "third_party/sgp4/NOTICE",
)
_STATION_DATA_FILES = (
    "_ref/satellite/Astra-6.3/terrain/README.md",
    "_ref/satellite/Astra-6.3/terrain/build.cpp",
    "_ref/satellite/Astra-6.3/geoid.md",
    "_ref/satellite/Astra-6.3/tools/geoid-data.py",
    "_ref/satellite/Astra-6.3/station-time-NOTICE.txt",
    "_ref/satellite/Astra-6.3/station-time-boundary-license.txt",
    "_ref/satellite/Astra-6.3/station-time-iana-license.txt",
    "_ref/satellite/Astra-6.3/tools/station-time-data.py",
)
_SIGNATURE_METADATA = (
    "third_party/sqisign/LICENSE", "third_party/sqisign/NOTICE",
    "third_party/fast-signatures/README.datapump.md",
    "third_party/fast-signatures/falcon1024/LICENSE", "third_party/fast-signatures/ml-dsa/LICENSE",
)
_XZ_BUILD_METADATA = {
    "AUTHORS", "CMakeLists.txt", "COPYING", "COPYING.0BSD", "COPYING.LGPLv2.1", "INSTALL", "README",
    "src/common/common_w32res.rc", "src/common/w32_application.manifest",
    "src/common/w32_application.manifest.comments.txt", "src/liblzma/liblzma.pc.in",
    "src/liblzma/liblzma_generic.map", "src/liblzma/liblzma_linux.map",
    "src/liblzma/liblzma_w32res.rc", "src/liblzma/validate_map.sh",
}
_PROBE_TOOLS = ("matrix-simulation.cpp", "native_source_bundle.py", "orbit_update.cpp")
_SATELLITE_FIXTURES = (
    "_ref/satellite/Astra-6.3/measurements/261221_032322.wav",
    "_ref/satellite/Astra-6.3/measurements/261221_042424.wav",
    "_ref/satellite/Astra-6.3/measurements/261221_044800.wav",
    "_ref/satellite/Astra-6.3/measurements/261221_060243.wav",
    "tests/fixtures/legacy/ft4-wsjtx-000000_000002.s16le",
    "tests/fixtures/legacy/ft8-wsjtx-210703_133430.s16le",
    "tests/fixtures/legacy/ft-fixtures.md", "tests/fixtures/legacy/ft-wsjtx-COPYING",
)
_TEST_SOURCES = (
    "tests/satellite_fixture_elements.cpp", "tests/test_native_offline.cpp",
    "tests/test_local_access.cpp", "tests/test_satellite_usb.cpp", "tests/test_satellite_mixer.cpp",
    "tests/test_satellite_terrain.cpp", "tests/test_satellite_cw.cpp", "tests/test_satellite_beacon_track.cpp",
    "tests/test_satellite_health.cpp", "tests/test_satellite_illumination.cpp",
    "tests/test_matrix_cuda_projection.cpp", "tests/test_matrix_simulation_vulkan.cpp",
    "tests/test_matrix_vulkan_coherent.cpp", "tests/test_matrix_vulkan_core.cpp",
    "tests/test_matrix_audio.cpp", "tests/test_matrix_channel_process.cpp",
    "tests/test_helper_carrier.cpp", "tests/test_helper_metadata.cpp",
    "tests/test_continuous_clock.cpp", "tests/test_stream_codec.cpp", "tests/fixture_crypto.hpp", "tests/fixture_keyfile.hpp",
    "tests/fixture_satellite_radio.hpp", "tests/test_satellite_live.cpp", "tests/test_satellite_panel.cpp", "tests/test_satellite_capture.cpp",
    "tests/test_satellite_catalog.cpp", "tests/test_satellite_detector.cpp",
    "tests/test_satellite_map.cpp", "tests/test_satellite_monitor.cpp",
    "tests/test_satellite_orbit.cpp", "tests/test_satellite_recovery.cpp",
    "tests/test_satellite_rig.cpp", "tests/test_satellite_storage.cpp",
    "tests/test_satellite_station_time.cpp", "tests/test_satellite_planning.cpp",
    "tests/test_satellite_link.cpp", "tests/test_satellite_passes.cpp", "tests/test_satellite_transfer.cpp",
    "tests/matrix_pass_bank.hpp", "tests/matrix_ao7_diversity.hpp", "tests/matrix_if_held.hpp",
    "tests/matrix_if_so131.hpp", "tests/matrix_interference_center.hpp", "tests/matrix_interference_composite.hpp",
    "tests/matrix_interference_hf.hpp", "tests/matrix_so131_coverage.hpp", "tests/matrix_so131_passes.hpp",
    "tests/matrix_so131_placement.hpp", "tests/matrix_so131_sparse.hpp", "tests/matrix_so50_coverage.hpp",
    "tests/matrix_so50_placement.hpp",
    "tests/test_satellite_region.cpp", "tests/test_satellite_traffic.cpp", "tests/test_satellite_simulation.cpp",
)
_EXACT_FILES = (*_TOP_FILES, *_SIGNATURE_METADATA, *_FT_METADATA, *_SGP4_FILES, *_STATION_DATA_FILES,
                "src/pump.manifest", "tools/build_capacity.py",
                *("tools/" + name for name in _PROBE_TOOLS),
                *_TEST_SOURCES, *_SATELLITE_FIXTURES,
                "third_party/xz/README.datapump.md", "third_party/vkfft/README.datapump.md",
                # This vendored encoder contains no key material. Source walks
                # still exclude private keys and credential-like filenames.
                "third_party/sqisign/src/signature/ref/lvlx/encode_secret.c",
                "third_party/qrcodegen/LICENSE", "third_party/qrcodegen/qrcodegen.cpp",
                "third_party/qrcodegen/qrcodegen.hpp")
_SECRET_NAME = re.compile(r"(?:secret|credential|password|token|private.?key|id_(?:rsa|ed25519))", re.I)
_SECRET_SUFFIXES = {".pem", ".key", ".p12", ".pfx"}
_PRUNE_DIRS = {"build", "build-debug", "build-release", "local-evidence", "env", "venv",
               ".venv", "__pycache__", "node_modules", "site-packages", ".cache"}
_GENERATED_DIR = re.compile(r"(?:^|[-_.])(?:build|env|venv|virtualenv)(?:$|[-_.])", re.I)


class BundleError(ValueError):
    """Unsafe or incomplete bundle input/output."""


def _safe_rel(path: str) -> str:
    if any(part in ("", ".", "..") for part in path.split("/")) or "\\" in path or "\x00" in path:
        raise BundleError(f"unsafe archive path: {path!r}")
    return path


def _eligible(rel: str) -> bool:
    parts = PurePosixPath(rel).parts
    name = parts[-1]
    return (not any(p.startswith(".") for p in parts)
            and not _SECRET_NAME.search(name)
            and Path(name).suffix.lower() not in _SECRET_SUFFIXES)


def _source_directory(name: str) -> bool:
    return (not name.startswith(".") and name.casefold() not in _PRUNE_DIRS
            and not _GENERATED_DIR.search(name) and not _SECRET_NAME.search(name))


@contextmanager
def _open_directory(path: PurePosixPath, *, dir_fd: int | None = None):
    """Open every component separately so ancestors cannot redirect a read."""
    flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
    parts = path.parts
    if dir_fd is None:
        fd = os.open(path.anchor, flags)
        parts = parts[1:]
    else:
        fd = os.dup(dir_fd)
    try:
        for part in parts:
            try:
                child = os.open(part, flags, dir_fd=fd)
            except OSError as exc:
                raise BundleError(f"unsafe or unavailable source directory: {path}") from exc
            os.close(fd)
            fd = child
        yield fd
    finally:
        os.close(fd)


def _snapshot(info: os.stat_result) -> tuple[int, ...]:
    return (info.st_dev, info.st_ino, info.st_mode, info.st_nlink,
            info.st_size, info.st_mtime_ns, info.st_ctime_ns)


def _read_source(root_fd: int, rel: str, inventoried: os.stat_result) -> bytes:
    path = PurePosixPath(_safe_rel(rel))
    with _open_directory(path.parent, dir_fd=root_fd) as parent:
        try:
            fd = os.open(path.name, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=parent)
            with os.fdopen(fd, "rb") as source:
                before = os.fstat(source.fileno())
                if not stat.S_ISREG(before.st_mode) or _snapshot(before) != _snapshot(inventoried):
                    raise BundleError(f"source changed after inventory: {rel}")
                data = source.read(before.st_size + 1)
                after = os.fstat(source.fileno())
                current = os.stat(path.name, dir_fd=parent, follow_symlinks=False)
                if (len(data) != before.st_size or _snapshot(after) != _snapshot(before)
                        or _snapshot(current) != _snapshot(before)):
                    raise BundleError(f"source changed during read: {rel}")
        except OSError as exc:
            raise BundleError(f"unsafe or unavailable source file: {rel}") from exc
    return data


def _inventory_file(root_fd: int, rel: str) -> os.stat_result:
    path = PurePosixPath(_safe_rel(rel))
    with _open_directory(path.parent, dir_fd=root_fd) as parent:
        info = os.stat(path.name, dir_fd=parent, follow_symlinks=False)
    if not stat.S_ISREG(info.st_mode):
        raise BundleError(f"required source must be a regular file: {rel}")
    return info


def _walk_sources(directory: int, prefix: str, suffixes: set[str]):
    for name in sorted(os.listdir(directory)):
        rel = _safe_rel(f"{prefix}/{name}")
        if not _eligible(rel):
            continue
        info = os.stat(name, dir_fd=directory, follow_symlinks=False)
        if stat.S_ISDIR(info.st_mode) and _source_directory(name):
            with _open_directory(PurePosixPath(name), dir_fd=directory) as child:
                if not os.path.samestat(info, os.fstat(child)):
                    raise BundleError(f"source directory changed during inventory: {rel}")
                yield from _walk_sources(child, rel, suffixes)
        elif stat.S_ISREG(info.st_mode) and PurePosixPath(name).suffix.lower() in suffixes:
            yield rel, info


def _collect(root_fd: int) -> list[tuple[str, os.stat_result, str | None]]:
    selected = {rel: (_inventory_file(root_fd, rel), None) for rel in _EXACT_FILES}
    for rel_dir, suffixes in (
        ("src", _NATIVE_SUFFIXES), ("include", _NATIVE_SUFFIXES), ("cmake", {".cmake"}),
        *((directory, _NATIVE_SUFFIXES) for directory in (*_SIGNATURE_SOURCES, *_FT_SOURCES)),
    ):
        with _open_directory(PurePosixPath(rel_dir), dir_fd=root_fd) as directory:
            selected.update((rel, (info, None)) for rel, info in _walk_sources(directory, rel_dir, suffixes))

    # The native build verifies every member of the pinned upstream inventory,
    # including license and platform build metadata. Keep that exact closure.
    inventory_info = _inventory_file(root_fd, _XZ_INVENTORY)
    selected[_XZ_INVENTORY] = (inventory_info, None)
    for line in _read_source(root_fd, _XZ_INVENTORY, inventory_info).decode("ascii").splitlines():
        digest, separator, path = line.partition("  ")
        path = _safe_rel(path)
        rel = f"third_party/xz/{path}"
        if (not separator or not re.fullmatch(r"[0-9a-f]{64}", digest) or rel in selected
                or not _eligible(rel) or not all(_source_directory(part) for part in path.split("/")[:-1])
                or (PurePosixPath(path).suffix.lower() not in _NATIVE_SUFFIXES | {".cmake"}
                    and path not in _XZ_BUILD_METADATA)):
            raise BundleError(f"invalid or disallowed XZ inventory entry: {path!r}")
        selected[rel] = (_inventory_file(root_fd, rel), digest)

    # VkFFT is an optional backend, but its pinned source participates in the
    # conservative production identity even when a bundle builds CUDA only.
    inventory_info = _inventory_file(root_fd, _VKFFT_INVENTORY)
    selected[_VKFFT_INVENTORY] = (inventory_info, None)
    for line in _read_source(root_fd, _VKFFT_INVENTORY, inventory_info).decode("ascii").splitlines():
        digest, separator, path = line.partition("  ")
        path = _safe_rel(path)
        rel = f"third_party/vkfft/{path}"
        if (not separator or not re.fullmatch(r"[0-9a-f]{64}", digest) or rel in selected
                or not _eligible(rel) or not all(_source_directory(part) for part in path.split("/")[:-1])
                or not (path == "LICENSE" or (path.startswith("vkFFT/") and PurePosixPath(path).suffix == ".h"))):
            raise BundleError(f"invalid or disallowed VkFFT inventory entry: {path!r}")
        selected[rel] = (_inventory_file(root_fd, rel), digest)

    required = {*_FT_BUILD_FILES, "cmake/LegacyFT.cmake", "cmake/VendoredLzma.cmake", "cmake/XzReceiveHardening.cmake",
                "cmake/TriadVulkan.cmake", "cmake/MatrixVulkan.cmake", "third_party/xz/CMakeLists.txt",
                "third_party/vkfft/vkFFT/vkFFT.h", "third_party/vkfft/LICENSE",
                "src/matrix/scoring_vulkan.cpp", "include/datapump/matrix/modem.hpp",
                "src/satellite/orbit.cpp", "src/satellite/catalog.cpp", "src/satellite/elements.cpp",
                "src/satellite/elements.inc",
                "src/satellite/station_time.cpp", "src/satellite/station_time_data.inc",
                "include/datapump/satellite/station_time.hpp",
                "include/datapump/satellite/orbit.hpp", "include/datapump/satellite/catalog.hpp"}
    absent = sorted(required - selected.keys())
    if absent:
        raise BundleError("source/build closure is incomplete; missing: " + ", ".join(absent))
    return [(rel, *selected[rel]) for rel in sorted(selected)]


def create_bundle(root: Path | str, destination: Path | str) -> dict[str, object]:
    root_arg = Path(root).absolute()
    root = Path("/" + os.path.abspath(root_arg).lstrip("/"))
    dest_arg = Path(destination)
    if dest_arg.is_symlink():
        raise BundleError("destination must not be a symlink")
    parent = dest_arg.parent.resolve(strict=True)
    dest = parent / dest_arg.name
    if dest.exists():
        raise BundleError(f"destination already exists: {dest}")
    if dest == root or root in dest.parents:
        raise BundleError("destination must be outside the source tree")
    if not dest.name.endswith((".tar.gz", ".tgz")):
        raise BundleError("destination must end in .tar.gz or .tgz")

    records = []
    payloads = []
    with _open_directory(root_arg) as root_fd:
        for rel, info, expected in _collect(root_fd):
            data = _read_source(root_fd, rel, info)
            digest = hashlib.sha256(data).hexdigest()
            if expected is not None and digest != expected:
                raise BundleError(f"modified pinned third-party source: {rel}")
            records.append({"path": rel, "size": len(data), "sha256": digest})
            payloads.append((rel, data))
    manifest = {"format": "datapump.native-worker-source.v1", "files": records}
    manifest_bytes = (json.dumps(manifest, sort_keys=True, separators=(",", ":")) + "\n").encode()

    # Build to memory first so failures cannot leave a partial destination.
    raw = io.BytesIO()
    with gzip.GzipFile(fileobj=raw, mode="wb", filename="", mtime=0, compresslevel=9) as gz:
        with tarfile.open(fileobj=gz, mode="w", format=tarfile.USTAR_FORMAT) as tar:
            for rel, data in payloads + [("BUNDLE-MANIFEST.json", manifest_bytes)]:
                info = tarfile.TarInfo(_safe_rel(rel))
                info.size = len(data)
                info.mode = 0o755 if rel == "build.sh" else 0o644
                info.uid = info.gid = 0
                info.uname = info.gname = ""
                info.mtime = 0
                tar.addfile(info, io.BytesIO(data))
    archive = raw.getvalue()
    # Exclusive create preserves collision safety if another process races us.
    fd = os.open(dest, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    try:
        with os.fdopen(fd, "wb") as out:
            out.write(archive)
    except BaseException:
        try:
            dest.unlink()
        except OSError:
            pass
        raise
    return {"path": str(dest), "compressed_bytes": len(archive), "file_count": len(records),
            "uncompressed_bytes": sum(r["size"] for r in records),
            "manifest_sha256": hashlib.sha256(manifest_bytes).hexdigest()}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args(argv)
    try:
        print(json.dumps(create_bundle(args.root, args.output), sort_keys=True))
    except (OSError, BundleError) as exc:
        print(f"native_source_bundle: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

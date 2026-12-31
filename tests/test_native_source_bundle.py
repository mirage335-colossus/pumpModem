from __future__ import annotations

import hashlib
import importlib.util
import json
from pathlib import Path
import posixpath
import re
import tarfile
import tempfile
import unittest
from unittest.mock import patch


MODULE = Path(__file__).resolve().parents[1] / "tools" / "native_source_bundle.py"
SPEC = importlib.util.spec_from_file_location("native_source_bundle", MODULE)
bundle = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(bundle)


class NativeSourceBundleTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.base = Path(self.temp.name)
        self.root = self.base / "repo"
        self.root.mkdir()
        xz_sources = {"CMakeLists.txt": "project(xz)\n", "src/lzma.c": "/* vendored */\n"}
        vkfft_sources = {"LICENSE": "Fixture MIT license\n", "vkFFT/vkFFT.h": "/* VkFFT fixture */\n"}
        for rel, content in {
            "CMakeLists.txt": "project(x)\n",
            "CMakePresets.json": "{}\n",
            "LICENSE": "Fixture license\n",
            "build.sh": "#!/bin/sh\n",
            "cmake/VendoredLzma.cmake": "# xz\n",
            "cmake/XzReceiveHardening.cmake": "# overlay\n",
            "cmake/TriadVulkan.cmake": "# native Vulkan accelerator\n",
            "cmake/MatrixVulkan.cmake": "# Matrix accelerator\n",
            "cmake/LegacyFT.cmake": "# Legacy FT\n",
            **{"tools/" + name: "" for name in bundle._PROBE_TOOLS},
            **{name: "" for name in (*bundle._TEST_SOURCES, *bundle._SATELLITE_FIXTURES)},
            "tools/build_capacity.py": "def usable_cpus(): return 1\n",
            "src/matrix/scoring_vulkan.cpp": "// native GPU source\n",
            "include/datapump/matrix/modem.hpp": "#pragma once\n",
            "src/satellite/orbit.cpp": "// satellite orbit\n",
            "src/satellite/catalog.cpp": "// satellite catalog\n",
            "src/satellite/elements.cpp": '#include "elements.inc"\n',
            "src/satellite/elements.inc": "// built-in satellite records\n",
            "src/satellite/station_time.cpp": '#include "station_time_data.inc"\n',
            "src/satellite/station_time_data.inc": "// station time tables\n",
            "include/datapump/satellite/station_time.hpp": "#pragma once\n",
            "include/datapump/satellite/orbit.hpp": "#pragma once\n",
            "include/datapump/satellite/catalog.hpp": "#pragma once\n",
            "src/decoder.cpp": "int decode() { return 0; }\n",
            "src/pump.manifest": "<assembly/>\n",
            "include/decoder.hpp": "#pragma once\n",
            "third_party/xz/README.datapump.md": "# Upstream license\n",
            "third_party/xz/UPSTREAM.sha256": "".join(
                f"{hashlib.sha256(content.encode()).hexdigest()}  {name}\n"
                for name, content in xz_sources.items()),
            **{f"third_party/xz/{name}": content for name, content in xz_sources.items()},
            "third_party/vkfft/README.datapump.md": "# Pinned VkFFT source\n",
            "third_party/vkfft/UPSTREAM.sha256": "".join(
                f"{hashlib.sha256(content.encode()).hexdigest()}  {name}\n"
                for name, content in vkfft_sources.items()),
            **{f"third_party/vkfft/{name}": content for name, content in vkfft_sources.items()},
            "third_party/qrcodegen/LICENSE": "Fixture license\n",
            "third_party/qrcodegen/qrcodegen.cpp": "// vendored\n",
            "third_party/qrcodegen/qrcodegen.hpp": "#pragma once\n",
            **{name: "Fixture license\n" for name in bundle._SIGNATURE_METADATA},
            **{name: "Fixture FT dependency\n" for name in (*bundle._FT_METADATA, *bundle._FT_BUILD_FILES)},
            **{name: "Fixture SGP4 dependency\n" for name in bundle._SGP4_FILES},
            **{name: "Fixture station dependency\n" for name in bundle._STATION_DATA_FILES},
            "third_party/sqisign/src/sqisign.c": "int fixture(void) { return 0; }\n",
            "third_party/sqisign/src/signature/ref/lvlx/encode_secret.c": "/* vendored implementation */\n",
            "third_party/fast-signatures/ml-dsa/mldsa/mldsa_native.c": "int fixture(void) { return 0; }\n",
        }.items():
            path = self.root / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content)

    def tearDown(self):
        self.temp.cleanup()

    def test_reproducible_archive_and_manifest_hashes(self):
        a, b = self.base / "a.tar.gz", self.base / "b.tar.gz"
        info = bundle.create_bundle(self.root, a)
        bundle.create_bundle(self.root, b)
        self.assertEqual(a.read_bytes(), b.read_bytes())
        with tarfile.open(a, "r:gz") as tar:
            names = tar.getnames()
            self.assertEqual(names, sorted(names[:-1]) + ["BUNDLE-MANIFEST.json"])
            manifest = json.load(tar.extractfile("BUNDLE-MANIFEST.json"))
            self.assertEqual(manifest["format"], "datapump.native-worker-source.v1")
            files = {row["path"]: row for row in manifest["files"]}
            for name, row in files.items():
                data = tar.extractfile(name).read()
                self.assertEqual(row["size"], len(data))
                self.assertEqual(row["sha256"], hashlib.sha256(data).hexdigest())
        self.assertEqual(info["compressed_bytes"], a.stat().st_size)

    def test_excludes_secrets_hidden_files_and_irrelevant_trees(self):
        (self.root / ".env").write_text("API_TOKEN=secret\n")
        (self.root / "src" / "private_key.pem").write_text("secret")
        (self.root / "src" / "ordinary.cpp").write_text("safe")
        (self.root / "src" / "records.csv").write_text("arbitrary records")
        (self.root / "third_party" / "xz" / "unpinned.c").write_text("unrelated code")
        (self.root / "third_party" / "vkfft" / "unpinned.h").write_text("unrelated code")
        (self.root / "build").mkdir()
        (self.root / "build" / "secret.txt").write_text("do not ship")
        for rel in ("src/build/cache.cpp", "include/env/leak.hpp", "cmake/customer-secret/config.cmake",
                    "third_party/sqisign/src/encode_secret.c"):
            path = self.root / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("do not ship")
        out = self.base / "bundle.tgz"
        bundle.create_bundle(self.root, out)
        with tarfile.open(out, "r:gz") as tar:
            names = tar.getnames()
        self.assertIn("src/ordinary.cpp", names)
        self.assertNotIn("src/records.csv", names)
        self.assertNotIn("third_party/xz/unpinned.c", names)
        self.assertNotIn("third_party/vkfft/unpinned.h", names)
        self.assertIn("third_party/sqisign/src/signature/ref/lvlx/encode_secret.c", names)
        self.assertNotIn("third_party/sqisign/src/encode_secret.c", names)
        self.assertFalse(any(".env" in n or "private_key" in n or n.startswith("build/")
                             or "/build/" in n or "/env/" in n or "customer-secret" in n
                             for n in names))

    def test_symlink_inputs_are_not_followed(self):
        outside = self.base / "outside.cpp"
        outside.write_text("outside")
        (self.root / "src" / "escape.cpp").symlink_to(outside)
        out = self.base / "bundle.tar.gz"
        bundle.create_bundle(self.root, out)
        with tarfile.open(out, "r:gz") as tar:
            self.assertNotIn("src/escape.cpp", tar.getnames())

    def test_rejects_unsafe_or_colliding_destination(self):
        with self.assertRaises(bundle.BundleError):
            bundle.create_bundle(self.root, self.root / "nested.tar.gz")
        with self.assertRaises(bundle.BundleError):
            bundle.create_bundle("/" + str(self.root), self.root / "nested.tar.gz")
        out = self.base / "exists.tar.gz"
        out.write_bytes(b"existing")
        with self.assertRaises(bundle.BundleError):
            bundle.create_bundle(self.root, out)
        self.assertEqual(out.read_bytes(), b"existing")

    def test_rejects_symlinked_source_root_and_allowlist_root(self):
        source_alias = self.base / "source-alias"
        source_alias.symlink_to(self.root, target_is_directory=True)
        with self.assertRaises(bundle.BundleError):
            bundle.create_bundle(source_alias, self.base / "root-link.tar.gz")

        outside = self.base / "outside-src"
        outside.mkdir()
        (outside / "leak.cpp").write_text("outside")
        (self.root / "src").rename(self.root / "src-original")
        (self.root / "src").symlink_to(outside, target_is_directory=True)
        with self.assertRaises(bundle.BundleError):
            bundle.create_bundle(self.root, self.base / "dir-link.tar.gz")

    def test_required_build_dependencies_are_included(self):
        out = self.base / "dependencies.tar.gz"
        bundle.create_bundle(self.root, out)
        with tarfile.open(out, "r:gz") as tar:
            names = tar.getnames()
        self.assertIn("tools/build_capacity.py", names)
        for source in (*bundle._TEST_SOURCES, *bundle._SATELLITE_FIXTURES):
            self.assertIn(source, names)
        self.assertIn("tools/matrix-simulation.cpp", names)
        self.assertIn("tools/orbit_update.cpp", names)
        self.assertIn("tools/native_source_bundle.py", names)
        self.assertIn("cmake/MatrixVulkan.cmake", names)
        self.assertIn("third_party/vkfft/UPSTREAM.sha256", names)
        self.assertIn("third_party/vkfft/vkFFT/vkFFT.h", names)
        self.assertIn("third_party/vkfft/LICENSE", names)
        self.assertIn("src/matrix/scoring_vulkan.cpp", names)
        self.assertIn("cmake/LegacyFT.cmake", names)
        self.assertIn("src/satellite/orbit.cpp", names)
        self.assertIn("src/satellite/elements.inc", names)
        for source in (*bundle._FT_METADATA, *bundle._FT_BUILD_FILES):
            self.assertIn(source, names)
        for source in (*bundle._SGP4_FILES, *bundle._STATION_DATA_FILES, "src/satellite/station_time_data.inc"):
            self.assertIn(source, names)

    def test_rejects_missing_satellite_elements(self):
        (self.root / "src/satellite/elements.inc").unlink()
        with self.assertRaisesRegex(bundle.BundleError, "elements.inc"):
            bundle.create_bundle(self.root, self.base / "missing-orbits.tar.gz")

    def test_rejects_missing_station_time_data(self):
        (self.root / "src/satellite/station_time_data.inc").unlink()
        with self.assertRaisesRegex(bundle.BundleError, "station_time_data.inc"):
            bundle.create_bundle(self.root, self.base / "missing-station-time.tar.gz")

    def test_rejects_incomplete_sgp4_dependency(self):
        (self.root / "third_party/sgp4/NOTICE").unlink()
        with self.assertRaisesRegex((bundle.BundleError, FileNotFoundError), "NOTICE"):
            bundle.create_bundle(self.root, self.base / "missing-sgp4.tar.gz")

    def test_rejects_incomplete_ft_dependency(self):
        missing = self.root / "third_party/ft8_lib/ft8/decode.c"
        missing.unlink()
        with self.assertRaisesRegex(bundle.BundleError, "ft8_lib/ft8/decode.c"):
            bundle.create_bundle(self.root, self.base / "missing-ft.tar.gz")

    def test_rejects_modified_or_disallowed_vkfft_inventory(self):
        header = self.root / "third_party/vkfft/vkFFT/vkFFT.h"
        header.write_text("modified pinned source")
        with self.assertRaisesRegex(bundle.BundleError, "modified pinned third-party source"):
            bundle.create_bundle(self.root, self.base / "modified-vkfft.tgz")
        inventory = self.root / "third_party/vkfft/UPSTREAM.sha256"
        inventory.write_text(f"{'0' * 64}  benchmark.py\n")
        with self.assertRaisesRegex(bundle.BundleError, "disallowed VkFFT inventory"):
            bundle.create_bundle(self.root, self.base / "disallowed-vkfft.tgz")

    def test_native_entrypoints_have_their_quoted_header_closure(self):
        out = self.base / "project.tar.gz"
        bundle.create_bundle(MODULE.parents[1], out)
        pending = ["tools/matrix-simulation.cpp", "tools/orbit_update.cpp", "src/satellite/orbit_update.cpp",
                   "src/satellite/orbit.cpp", "src/satellite/elements.cpp",
                   "src/satellite/station_time.cpp", *bundle._TEST_SOURCES]
        seen = set()
        with tarfile.open(out, "r:gz") as tar:
            names = set(tar.getnames())
            while pending:
                source = pending.pop()
                if source in seen:
                    continue
                seen.add(source)
                with tar.extractfile(source) as member:
                    includes = re.findall(rb'^\s*#\s*include\s*"([^"\r\n]+)"', member.read(), re.MULTILINE)
                for header in includes:
                    candidates = [posixpath.normpath(posixpath.join(directory, header.decode("ascii")))
                                  for directory in (posixpath.dirname(source), "src", "include", "tools",
                                                    "third_party/sgp4")]
                    shipped = next((path for path in candidates if path in names), None)
                    self.assertIsNotNone(shipped, f"Bundle omits {header!r} included by {source}")
                    pending.append(shipped)

    def test_ft_dependency_has_quoted_header_closure(self):
        out = self.base / "ft-project.tar.gz"
        bundle.create_bundle(MODULE.parents[1], out)
        with tarfile.open(out, "r:gz") as tar:
            names = set(tar.getnames())
            for source in bundle._FT_BUILD_FILES:
                with tar.extractfile(source) as member:
                    includes = re.findall(rb'^\s*#\s*include\s*"([^"\r\n]+)"', member.read(), re.MULTILINE)
                for header in includes:
                    path = posixpath.normpath(posixpath.join(posixpath.dirname(source), header.decode("ascii")))
                    self.assertIn(path, names, f"Bundle omits {header!r} included by {source}")

    def test_rejects_replacement_after_inventory(self):
        outside = self.base / "outside.cpp"
        outside.write_text("outside")
        victim = self.root / "src" / "decoder.cpp"
        original = victim.read_bytes()
        collect = bundle._collect

        def replace_after_inventory(root_fd):
            entries = collect(root_fd)
            victim.unlink()
            victim.symlink_to(outside)
            return entries

        out = self.base / "leaf-replacement.tgz"
        with patch.object(bundle, "_collect", side_effect=replace_after_inventory):
            with self.assertRaises(bundle.BundleError):
                bundle.create_bundle(self.root, out)
        self.assertFalse(out.exists())
        self.assertEqual(outside.read_text(), "outside")

        def replace_with_regular_file(root_fd):
            entries = collect(root_fd)
            replacement = self.base / "replacement.cpp"
            replacement.write_bytes(original)
            replacement.replace(victim)
            return entries

        victim.unlink()
        victim.write_bytes(original)
        out = self.base / "regular-replacement.tgz"
        with patch.object(bundle, "_collect", side_effect=replace_with_regular_file):
            with self.assertRaisesRegex(bundle.BundleError, "changed after inventory"):
                bundle.create_bundle(self.root, out)
        self.assertFalse(out.exists())

    def test_rejects_ancestor_symlink_after_inventory(self):
        outside = self.base / "outside-src"
        outside.mkdir()
        (outside / "decoder.cpp").write_text("outside")
        collect = bundle._collect

        def replace_after_inventory(root_fd):
            entries = collect(root_fd)
            (self.root / "src").rename(self.base / "original-src")
            (self.root / "src").symlink_to(outside, target_is_directory=True)
            return entries

        out = self.base / "ancestor-replacement.tgz"
        with patch.object(bundle, "_collect", side_effect=replace_after_inventory):
            with self.assertRaises(bundle.BundleError):
                bundle.create_bundle(self.root, out)
        self.assertFalse(out.exists())


if __name__ == "__main__":
    unittest.main()

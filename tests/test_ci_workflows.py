#!/usr/bin/env python3
"""Check shared workflow wiring and retained native test coverage."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
WORKFLOWS = ROOT / '.github/workflows'


class Workflows(unittest.TestCase):
    def test_reusable_workflows_exist(self):
        for path in WORKFLOWS.glob('*.yml'):
            for name in re.findall(r'uses:\s*\./\.github/workflows/([^\s]+)', path.read_text()):
                with self.subTest(workflow=path.name, dependency=name):
                    self.assertTrue((WORKFLOWS / name).is_file())

    def test_native_platforms_build_retained_partitions(self):
        for filename in ('native-linux.yml', 'native-windows.yml'):
            source = (WORKFLOWS / filename).read_text()
            for scope in ('fast', 'legacy', 'matrix'):
                with self.subTest(workflow=filename, scope=scope):
                    self.assertIn(f'        - {scope}\n', source)
            self.assertIn('datapump-tests-', source)
            self.assertIn('tools/run-ci-tests.py --build-dir build --scope', source)
        ci = (WORKFLOWS / 'ci.yml').read_text()
        for job in ('linux-tests', 'windows-tests'):
            body = re.split(r'\n  [a-zA-Z][\w-]*:', ci.split(f'  {job}:\n', 1)[1], maxsplit=1)[0]
            for scope in ('fast', 'legacy', 'matrix'):
                self.assertIn(f'        - {scope}\n', body)

    def test_release_builds_do_not_depend_on_retired_jobs(self):
        release = (WORKFLOWS / 'release.yml').read_text()
        self.assertNotIn('triad-abbreviated', release)
        self.assertIn('needs: [metadata, linux, windows, wasm]', release)

    def test_retained_gpu_sdk_builds_enable_vulkan(self):
        for workflow in ('sdk-build.yml', 'sdk-application.yml'):
            self.assertIn('-DDATAPUMP_TRIAD_VULKAN=ON', (WORKFLOWS / workflow).read_text())

    def test_matrix_vulkan_requires_physical_device_for_gpu_checks(self):
        source = (WORKFLOWS / 'matrix-vulkan.yml').read_text()
        plan, device = source.split('  actual-gpu:\n', 1)
        self.assertIn("runs-on: ubuntu-24.04", plan)
        self.assertIn("-DDATAPUMP_TRIAD_VULKAN_REQUIRE_DEVICE=OFF", plan)
        self.assertIn("--target test_matrix_vulkan_core", plan)
        self.assertIn("-R '^matrix_vulkan_core_plan$' --no-tests=error", plan)
        self.assertIn("if: inputs.run_gpu", device)
        self.assertIn("needs: build-and-plan", device)
        self.assertIn("runs-on: [self-hosted, linux, x64, matrix-vulkan]", device)
        self.assertIn("-DDATAPUMP_TRIAD_VULKAN_REQUIRE_DEVICE=ON", device)
        for target in ('test_matrix_vulkan_core', 'test_matrix_vulkan_coherent',
                       'test_matrix_simulation_vulkan'):
            self.assertIn(target, device)
        self.assertIn("-L '^matrix_gpu$' --no-tests=error", device)
        self.assertNotIn('continue-on-error', source)
        cmake = (ROOT / 'CMakeLists.txt').read_text()
        registration = cmake.split('# Only explicit hardware qualification', 1)[1].split('endif()', 1)[0]
        self.assertIn('if(DATAPUMP_TRIAD_VULKAN_REQUIRE_DEVICE)', registration)
        for test in ('matrix_vulkan_core', 'matrix_vulkan_coherent', 'matrix_simulation_vulkan'):
            self.assertIn(test, registration)
        self.assertIn('add_test(NAME ${check} COMMAND test_${check})', registration)
        self.assertIn('set_tests_properties(${check} PROPERTIES LABELS "matrix_gpu"', registration)


if __name__ == '__main__':
    unittest.main()

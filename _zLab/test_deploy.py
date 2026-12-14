import contextlib
import hashlib
import io
import itertools
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile
import threading
import types
import unittest
from unittest.mock import patch

import deploy


def remote_wrapper(destination):
    root_assignment = "directory = '/workspace/pump-lab-live' if profile == 'live' else '/workspace/pump-lab'"
    if root_assignment not in deploy.REMOTE_DEPLOY:
        raise AssertionError('Cannot redirect fixture deployment root')
    return deploy.REMOTE_DEPLOY.replace(root_assignment, 'directory = ' + repr(str(destination)), 1)


def revision_path(destination, payload, mode, profile, builder):
    source = hashlib.sha256(payload).hexdigest()
    build_id = hashlib.sha256(builder.encode()).hexdigest()
    revision = deploy.deployment_revision(source, mode, profile, build_id)
    return Path(destination) / 'revisions' / revision


def fixture_archive(files):
    payload = io.BytesIO()
    with tarfile.open(fileobj=payload, mode='w:gz') as archive:
        for name, data in files.items():
            entry = tarfile.TarInfo(name)
            entry.size = len(data)
            archive.addfile(entry, io.BytesIO(data))
    return payload.getvalue()


class DeployTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.known = self.root / 'known_hosts'
        self.known.write_text('example ssh-ed25519 AAAA\n')
        self.calls = []

    def bundle(self, root, dest, **kwargs):
        dest.write_bytes(b'test archive')

    def runner(self, argv, **kwargs):
        self.calls.append((argv, kwargs))
        return types.SimpleNamespace(returncode=0)

    def test_commands_are_fixed_authenticated_and_hash_bound(self):
        with patch.object(deploy.bundle, 'create_bundle', side_effect=self.bundle):
            result = deploy.deploy('pod.example.com', 'root', 2244, self.known,
                                   mode='cuda', runner=self.runner)
        revision = revision_path('/workspace/pump-lab', b'test archive', 'cuda', 'simulation', deploy.REMOTE_BUILD)
        self.assertEqual(result, str(revision / 'build/lab/datapump-worker'))
        self.assertEqual(len(self.calls), 1)
        command = self.calls[0][0]
        self.assertIn('StrictHostKeyChecking=yes', command)
        self.assertIn('UserKnownHostsFile=' + str(self.known), command)
        self.assertIn('BatchMode=yes', command)
        self.assertEqual(command[1:3], ['-F', '/dev/null'])
        digest = hashlib.sha256(b'test archive').hexdigest()
        remote = shlex.split(command[-1])
        self.assertEqual(remote[:2], ['python3', '-c'])
        self.assertEqual(remote[-4:], [digest, 'cuda', 'simulation', '12'])
        self.assertIn(deploy.REMOTE_DEPLOY, remote[2])
        self.assertEqual(self.calls[0][1]['input'], b'test archive')

    def test_live_profile_command_and_path(self):
        digest = hashlib.sha256(b'test archive').hexdigest()
        for mode in ('cuda', 'vulkan'):
            with self.subTest(mode=mode), patch.object(deploy.bundle, 'create_bundle', side_effect=self.bundle):
                result = deploy.deploy('pod.example.com', 'root', 22, self.known,
                                       mode=mode, profile='live', runner=self.runner)
                revision = revision_path('/workspace/pump-lab-live', b'test archive', mode, 'live', deploy.REMOTE_BUILD)
                self.assertEqual(result, str(revision / 'build/lab/datapump-lab-worker'))
                self.assertEqual(shlex.split(self.calls[-1][0][-1])[-4:], [digest, mode, 'live', '12'])

    def test_default_and_legacy_cpu_request_the_same_gpu_capable_build(self):
        with patch.object(deploy.bundle, 'create_bundle', side_effect=self.bundle):
            deploy.deploy('pod.example.com', 'root', 22, self.known, runner=self.runner)
            deploy.deploy('pod.example.com', 'root', 22, self.known, mode='cpu', runner=self.runner)
        default, alias = [shlex.split(call[0][-1]) for call in self.calls]
        self.assertEqual(default, alias)
        self.assertEqual(default[-3], 'gpu')

    def test_invalid_connection_and_mode_never_execute(self):
        for host in ('-oProxyCommand=evil', 'bad;touch', 'a/b', 'bad:22', 'foo\nbar'):
            with self.subTest(host=host), self.assertRaises(ValueError):
                deploy.deploy(host, 'root', 22, self.known, runner=self.runner)
        for user in ('root;evil', '-x', 'u@h', 'a b'):
            with self.subTest(user=user), self.assertRaises(ValueError):
                deploy.deploy('127.0.0.1', user, 22, self.known, runner=self.runner)
        for port in (0, 65536, True, '22'):
            with self.subTest(port=port), self.assertRaises(ValueError):
                deploy.deploy('127.0.0.1', 'root', port, self.known, runner=self.runner)
        with self.assertRaises(ValueError):
            deploy.deploy('127.0.0.1', 'root', 22, self.known, mode='cuda;bad', runner=self.runner)
        with self.assertRaises(ValueError):
            deploy.deploy('127.0.0.1', 'root', 22, self.known, profile='live;bad', runner=self.runner)
        token_path = self.root / 'known%h'
        token_path.write_text('irrelevant')
        with self.assertRaises(ValueError):
            deploy.deploy('example.com', 'root', 22, token_path, runner=self.runner)
        dollar_path = self.root / 'known${USER}'
        dollar_path.write_text('irrelevant')
        with self.assertRaises(ValueError):
            deploy.deploy('example.com', 'root', 22, dollar_path, runner=self.runner)
        self.assertEqual(self.calls, [])

    def test_bounded_process_drains_output_and_times_out(self):
        code, tail = deploy._bounded_process([sys.executable, '-c',
            "import sys; data=sys.stdin.buffer.read(); sys.stdout.buffer.write(b'x'*2000000+b'END'+str(len(data)).encode())"],
            b'z'*100000, 10)
        self.assertEqual(code, 0)
        self.assertLessEqual(len(tail), 4096)
        self.assertTrue(tail.endswith(b'END100000'))
        with self.assertRaises(deploy.DeployError) as broken:
            deploy._bounded_process([sys.executable, '-c', 'pass'], b'z' * 2000000, 10)
        self.assertTrue(broken.exception.uncertain)
        code, tail = deploy._bounded_process([sys.executable, '-c',
            "import sys; print('Deployment is already running'); sys.exit(1)"], b'z' * 2000000, 10)
        self.assertEqual(code, 1)
        self.assertIn(b'Deployment is already running', tail)
        with self.assertRaises(subprocess.TimeoutExpired):
            deploy._bounded_process([sys.executable, '-c', 'import time; time.sleep(5)'], None, .1)

    def test_build_failure_reports_early_diagnostic_before_recent_output(self):
        source = """import sys, time
sys.stdout.write('FAILED: ' + 'x' * 6000 + '\\n')
sys.stdout.flush()
time.sleep(.03)
sys.stdout.write('src/foo.cpp.o: in function `key_export`:\\n')
sys.stdout.flush()
time.sleep(.03)
sys.stdout.write(\"src/foo.cpp.o: undefined reference to `secret_key_to_bytes'\\n\")
sys.stdout.write('warning: ' + 'x' * 6000 + '\\n')
sys.stdout.write('late build output\\n')
sys.stdout.flush()
raise SystemExit(1)
"""
        with self.assertRaises(deploy.DeployError) as caught:
            deploy._run([sys.executable, '-u', '-c', source], stage='Remote build',
                        timeout=5, runner=None)
        message = str(caught.exception)
        self.assertLess(message.index('Build diagnostic:'), message.index('Recent output:'))
        self.assertIn("src/foo.cpp.o: undefined reference to `secret_key_to_bytes'", message)
        self.assertIn('late build output', message)
        self.assertIn("src/foo.cpp.o: undefined reference to `secret_key_to_bytes'", message[:1000])
        self.assertIn("src/foo.cpp.o: undefined reference to `secret_key_to_bytes'", caught.exception.summary)
        self.assertNotIn('late build output', caught.exception.summary)
        self.assertLess(len(message), 8000)

    def test_quiet_remote_configure_failure_reports_cmake_signal_without_probe_output(self):
        # Reuse the deployer's measured subprocess code and remote wrapper.
        # The fixture stops a local stand-in for CMake after verbose probes.
        measure = deploy.REMOTE_BUILD.partition('measure_stage() {')[2].partition('\n}\n')[0] + '\n}'
        source = (
            "import os, signal, sys;"
            "print('-- Performing Test HAVE_COMPILER_OPTION_-Wflexible-array-extensions - Failed\\n' * 100, end='');"
            "sys.stdout.flush();"
            "os.kill(os.getpid(), signal.SIGKILL)"
        )
        command = shlex.join([sys.executable, '-c', source])
        builder = ('set -eu\nmeasure_stage() {' + measure + '\n'
                   'echo PUMP_LAB_STAGE=configure\nmeasure_stage configure ' + command + '\n')
        script = 'BUILD = ' + repr(builder) + "\nRESOURCES = ''\n" + remote_wrapper(self.root / 'managed')
        archive = b'archive'
        digest = hashlib.sha256(archive).hexdigest()
        with self.assertRaises(deploy.DeployError) as caught:
            deploy._run([sys.executable, '-c', script, digest, 'gpu', 'simulation', str(len(archive))],
                        stage='Deploying the remote worker', timeout=10, runner=None, input_data=archive)
        self.assertFalse(caught.exception.uncertain)
        self.assertEqual(caught.exception.summary, 'Deploying the remote worker failed during configure (signal 9).')
        full = str(caught.exception)
        self.assertTrue(full.split('Recent output:\n')[1].startswith('-- Performing Test '))
        self.assertIn('PUMP_LAB_COMMAND_STATUS=configure -9', full)
        self.assertIn('PUMP_LAB_BUILD_STATUS=', full)
        self.assertLessEqual(len(full.split('Recent output:\n')[1].encode()), deploy._OUTPUT_TAIL_BYTES)

    def test_preflight_failure_and_timeout_summaries_keep_useful_details(self):
        with self.assertRaises(deploy.DeployError) as caught:
            deploy._run([sys.executable, '-c', "raise SystemExit('Deployment is already running')"],
                        stage='Deploying the remote worker', timeout=4, runner=None)
        self.assertIn('Deployment is already running', caught.exception.summary)
        with self.assertRaises(deploy.DeployError) as caught:
            deploy._run([sys.executable, '-u', '-c', "import time; print('PUMP_LAB_STAGE=compile'); time.sleep(5)"],
                        stage='Deploying the remote worker', timeout=.5, runner=None)
        self.assertTrue(caught.exception.uncertain)
        self.assertIn('timed out during compile', caught.exception.summary)

    def test_build_diagnostics_handle_split_and_bound_long_lines(self):
        diagnostics = deploy._BuildDiagnostics()
        diagnostics.feed(b'progress warning: an error: wording\nCMake Err')
        diagnostics.feed(b'or at CMakeLists.txt:17 (missing_dependency):\n\n  Compiler package is unavailable.\n')
        diagnostics.feed(b'collect2: error: ld returned 1')
        diagnostics.finish()
        rendered = diagnostics.render()
        self.assertNotIn('progress warning', rendered)
        self.assertIn('CMake Error at CMakeLists.txt:17', rendered)
        self.assertIn('Compiler package is unavailable.', rendered)
        self.assertLessEqual(len(diagnostics._pending), diagnostics._MAX_LINE)

        generation = deploy._BuildDiagnostics()
        generation.feed(b'CMake Error in CMakeLists.txt:\n'
                        b'  Imported target references a missing dependency.\n'
                        b'CMake Generate step failed.\n')
        self.assertIn('Imported target references a missing dependency.', generation.render())

        fallback = deploy._BuildDiagnostics()
        fallback.feed(b'FAILED: ' + b'x' * 10000 + b'\n')
        self.assertIn('[line truncated]', fallback.render())
        self.assertLess(len(fallback.render()), 300)

        nvcc = deploy._BuildDiagnostics()
        nvcc.feed(b'kernel.cu(79): error: unsupported instruction\n')
        self.assertIn('kernel.cu(79): error:', nvcc.render())

        final_line = deploy._BuildDiagnostics()
        final_line.feed(b'collect2: error: ld returned 1')
        final_line.finish()
        self.assertIn('collect2: error: ld returned 1', final_line.render())

        staged = deploy._BuildDiagnostics()
        staged.feed(b'PUMP_LAB_STAGE=configure\nCMake Error: optional dependency probe failed\n'
                    b'PUMP_LAB_STAGE=compile\nFILE.cpp:7: error: useful diagnostic\n'
                    b'PUMP_LAB_COMMAND_STATUS=config')
        staged.feed(b'ure 42\nPUMP_LAB_COMMAND_STATUS=compile 78\nPUMP_LAB_BUILD_STATUS=78\n')
        staged.finish()
        self.assertEqual(staged.stage, b'compile')
        self.assertEqual(staged.command_status, 78)
        self.assertEqual(staged.build_status, 78)
        self.assertNotIn('optional dependency probe', staged.render())
        self.assertIn('useful diagnostic', staged.render())

    def test_progress_allowlist_rejects_partial_and_arbitrary_output(self):
        statuses = []
        read_progress = deploy._stage_reader(statuses.append)
        read_progress(b'PUMP_LAB_STAGE=up')
        read_progress(b'load\r\nPUMP_LAB_STAGE=upload\nPUMP_LAB_STAGE=private value\n')
        read_progress(b'x' * 1024)
        read_progress(b'PUMP_LAB_STAGE=compile\nPUMP_LAB_STAGE=configure\nPUMP_LAB_STAGE=check')
        self.assertEqual(statuses, [deploy._STAGE_MESSAGES[b'upload'], deploy._STAGE_MESSAGES[b'configure']])

        statuses.clear()
        read_progress = deploy._stage_reader(statuses.append)
        read_progress(b'PUMP_LAB_BUILD_JOBS=')
        read_progress(b'16\nPUMP_LAB_STAGE=com')
        read_progress(b'pile\n')
        self.assertEqual(statuses, [deploy._STAGE_MESSAGES[b'compile'] + ' (16 parallel jobs)'])
        statuses.clear()
        read_progress = deploy._stage_reader(statuses.append)
        read_progress(b'PUMP_LAB_BUILD_JOBS=99999\nPUMP_LAB_STAGE=compile\n')
        self.assertEqual(statuses, [deploy._STAGE_MESSAGES[b'compile']])

    def test_progress_is_delivered_before_remote_build_finishes(self):
        destination = self.root / 'managed'
        script = remote_wrapper(destination)
        build = '''set -eu
echo PUMP_LAB_STAGE=compile
python3 -c "import time; from pathlib import Path; gate=Path('ready'); exec('while not gate.exists(): time.sleep(.01)')"
mkdir -p build/lab _zLab
printf 'relay' > _zLab/worker_relay.py
printf '#!/bin/sh\nexit 0\n' > build/lab/datapump-worker
chmod +x build/lab/datapump-worker
echo PUMP_LAB_MODE=vulkan
'''
        code = 'BUILD = ' + repr(build) + "\nRESOURCES = ''\n" + script
        data = b'archive'
        digest = hashlib.sha256(data).hexdigest()
        stages = []

        def progress(message):
            stages.append(message)
            if message == deploy._STAGE_MESSAGES[b'compile']:
                (revision_path(destination, data, 'gpu', 'simulation', build) / 'ready').touch()

        status, tail = deploy._bounded_process(
            [sys.executable, '-c', code, digest, 'gpu', 'simulation', str(len(data))],
            data, 4, on_progress=progress)
        self.assertEqual(status, 0, tail)
        self.assertEqual(stages, [deploy._STAGE_MESSAGES[b'upload'], deploy._STAGE_MESSAGES[b'compile']])

    def test_deployment_cancelled_before_ssh_and_during_remote_build(self):
        cancelled = threading.Event()
        cancelled.set()
        with patch.object(deploy.bundle, 'create_bundle') as bundle:
            with self.assertRaisesRegex(deploy.DeployError, 'cancelled before starting SSH'):
                deploy.deploy('pod.example.com', 'root', 22, self.known, runner=self.runner,
                              cancelled=cancelled)
        bundle.assert_not_called()
        self.assertEqual(self.calls, [])
        cancelled.clear()

        def cancel_on_compile(message):
            self.assertEqual(message, deploy._STAGE_MESSAGES[b'compile'])
            cancelled.set()

        with self.assertRaises(deploy.DeployError) as stopped:
            deploy._bounded_process([sys.executable, '-u', '-c',
                                    "import time; print('PUMP_LAB_STAGE=compile'); time.sleep(10)"],
                                    None, 3, on_progress=cancel_on_compile, cancelled=cancelled)
        self.assertTrue(stopped.exception.uncertain)

    def test_timeout_and_disconnect_are_uncertain(self):
        def timeout(*args, **kwargs):
            raise subprocess.TimeoutExpired(args[0], 1)
        with patch.object(deploy.bundle, 'create_bundle', side_effect=self.bundle):
            with self.assertRaises(deploy.DeployError) as caught:
                deploy.deploy('example.com', 'root', 22, self.known, runner=timeout)
            self.assertTrue(caught.exception.uncertain)
            with self.assertRaises(deploy.DeployError) as caught:
                deploy.deploy('example.com', 'root', 22, self.known,
                              runner=lambda *a, **kw: types.SimpleNamespace(returncode=255))
            self.assertTrue(caught.exception.uncertain)

    def test_deployment_stages_share_one_deadline(self):
        with patch.object(deploy.bundle, 'create_bundle', side_effect=self.bundle), \
             patch.object(deploy.time, 'monotonic', side_effect=[100, 101]):
            deploy.deploy('pod.example.com', 'root', 22, self.known, runner=self.runner, timeout=10)
        self.assertEqual([call[1]['timeout'] for call in self.calls], [9])

        self.calls.clear()
        with patch.object(deploy.bundle, 'create_bundle', side_effect=self.bundle), \
             patch.object(deploy.time, 'monotonic', side_effect=[100, 110]), \
             self.assertRaisesRegex(deploy.DeployError, 'deadline'):
            deploy.deploy('pod.example.com', 'root', 22, self.known, runner=self.runner, timeout=10)
        self.assertEqual(len(self.calls), 0)

    def test_remote_build_modes_execute_correct_flags(self):
        # Exercise the actual POSIX script with fake CMake and fake Torch. This
        # checks branching/arguments, not CUDA availability or a real build.
        cases = itertools.product(('cuda', 'vulkan', 'gpu'), ('simulation', 'live'),
                                  ('ninja', 'make', 'existing-make'))
        for requested, profile, generator_case in (*cases, ('native-cpu', 'simulation', 'ninja'),
                                                    ('native-cpu-prepared', 'simulation', 'ninja'),
                                                    ('cuda-unavailable', 'simulation', 'ninja'),
                                                    ('gpu-no-icd-or-toolkit', 'simulation', 'ninja'),
                                                    ('gpu-no-icd-or-toolkit', 'live', 'ninja'),
                                                    ('gpu-cuda-no-icd', 'live', 'ninja'),
                                                    ('gpu-cuda-preparation-fails', 'live', 'ninja'),
                                                    ('gpu-cuda-configure-fails', 'live', 'ninja')):
            cuda_unavailable = requested == 'cuda-unavailable'
            no_toolkit = requested == 'gpu-no-icd-or-toolkit'
            no_nvidia_icd = no_toolkit or requested == 'gpu-cuda-no-icd'
            preparation_fails = requested == 'gpu-cuda-preparation-fails'
            configure_fails = requested == 'gpu-cuda-configure-fails'
            native_prepared = requested == 'native-cpu-prepared'
            mode = ('cuda' if cuda_unavailable else 'gpu' if requested.startswith('gpu-')
                    else 'native-cpu' if native_prepared else requested)
            with self.subTest(mode=requested, profile=profile, generator=generator_case):
                home = self.root / (requested + '-' + profile + '-' + generator_case)
                home.mkdir(mode=0o700)
                sizing = (b"import sys\nassert sys.argv[1] == '--runpod'\n"
                          b"print({'vulkan': 12, 'cuda': 8, 'cpu': 24}[sys.argv[2]])\n")
                files = {'source-file': b'x', 'tools/build_capacity.py': sizing,
                         '_zLab/worker_relay.py': b'# relay fixture\n'}
                bin_dir = home / 'bin'
                bin_dir.mkdir()
                cmake = bin_dir / 'cmake'
                cmake.write_text('''#!/bin/sh
printf '%s\\n' "$*" >> "$CMAKE_LOG"
if [ "$1" = -S ]; then
  case "${FAIL_DUAL:-}: $* " in
    1:*" -DDATAPUMP_TRIAD_VULKAN=ON "*) exit 46 ;;
  esac
  mkdir -p build/lab
  generator="Unix Makefiles"
  previous=$(sed -n 's/^CMAKE_GENERATOR:INTERNAL=//p' build/lab/CMakeCache.txt 2>/dev/null | sed -n '1p')
  [ -z "$previous" ] || generator=$previous
  while [ "$#" -gt 0 ]; do
    if [ "$1" = -G ]; then
      shift
      generator=$1
    fi
    shift
  done
  printf 'CMAKE_GENERATOR:INTERNAL=%s\\nCMAKE_CXX_COMPILER:FILEPATH=/usr/bin/c++\\n' "$generator" > build/lab/CMakeCache.txt
  if [ "$FAKE_GENERATOR" = make ]; then
    printf 'Compiler: \\nC++ launcher: \\n' > build/lab/build-info.txt
  else
    printf 'Compiler: GNU 14.2.0\\nC++ launcher: /usr/bin/ccache\\n' > build/lab/build-info.txt
  fi
fi
if [ "$1" = --build ]; then
  mkdir -p build/lab
  for target in datapump-worker datapump-lab-worker triad_receiver_probe; do
    printf '#!/bin/sh\\necho no-socket-boundary\\n' > "build/lab/$target"
    chmod +x "build/lab/$target"
  done
fi
''')
                cmake.chmod(0o755)
                (bin_dir / 'ninja').write_text('#!/bin/sh\\nexit 0\\n')
                (bin_dir / 'ninja').chmod(0o755)
                torch = home / 'torch'
                torch.mkdir()
                (torch / '__init__.py').write_text('''__version__ = "fake"
class cuda:
 @staticmethod
 def is_available(): return True
 @staticmethod
 def get_device_name(): return "fake GPU"
 @staticmethod
 def get_device_properties(index):
  class properties:
   total_memory = 12345678
   uuid = "MIG-fake-uuid"
  return properties()
 @staticmethod
 def get_device_capability(): return (12, 0)
class version: cuda = "fake"
def compiled_with_cxx11_abi(): return True
''')
                (torch / 'utils.py').write_text('cmake_prefix_path = "/fake/torch"\n')
                log = home / 'cmake.log'
                for name in ('sh', 'tar', 'gzip', 'sha256sum', 'chmod', 'mkdir', 'dirname', 'readlink', 'timeout', 'sed', 'echo'):
                    (bin_dir / name).symlink_to(shutil.which(name))
                (bin_dir / 'python3').symlink_to(sys.executable)
                apt_get = bin_dir / 'apt-get'
                apt_get.write_text('#!/bin/sh\nprintf "%s\\n" "$*" >> "$APT_LOG"\n')
                apt_get.chmod(0o755)
                if mode == 'native-cpu':
                    dpkg_query = bin_dir / 'dpkg-query'
                    status = 'installed' if native_prepared else 'not-installed'
                    dpkg_query.write_text(f'#!/bin/sh\nprintf "%s" {status}\n')
                    dpkg_query.chmod(0o755)
                # A retry's prior CMake cache survives extraction. Seed it
                # immediately after the mocked source unpack, matching that
                # remote lifecycle rather than creating it before upload.
                tar = bin_dir / 'tar'
                tar.unlink()
                tar.write_text('''#!/bin/sh
/bin/tar "$@"
if [ "${FAKE_GENERATOR:-}" = existing-make ]; then
  mkdir -p build/lab
  printf 'CMAKE_GENERATOR:INTERNAL=Unix Makefiles\\n' > build/lab/CMakeCache.txt
fi
''')
                tar.chmod(0o755)
                if generator_case == 'make':
                    (bin_dir / 'ninja').unlink()
                env = {**os.environ, 'PATH': str(bin_dir),
                       'PYTHONPATH': str(home), 'CMAKE_LOG': str(log),
                       'APT_LOG': str(home / 'apt.log'), 'FAKE_GENERATOR': generator_case,
                       'FAIL_DUAL': '1' if configure_fails else '0'}
                toolkit = home / 'toolkit'
                nvcc = toolkit / 'bin' / 'nvcc'
                for key in ('CUDACXX', 'CUDA_HOME', 'CUDA_PATH', 'CUDAToolkit_ROOT'):
                    env.pop(key, None)
                # The ordinary deployment must also work without a CUDA
                # toolkit or a private NVIDIA ICD on either worker profile.
                has_toolkit = not no_toolkit and not (mode == 'vulkan' and generator_case == 'make')
                if has_toolkit:
                    nvcc.parent.mkdir(parents=True)
                    nvcc.touch(mode=0o755)
                    if profile == 'live':
                        env['CUDACXX'] = str(nvcc)
                cuda_probe_unavailable = mode == 'gpu' and profile == 'simulation'
                vulkan = mode == 'vulkan' or (mode == 'gpu' and (not has_toolkit or cuda_probe_unavailable))
                prepare_vulkan = vulkan or mode == 'gpu'
                if has_toolkit:
                    # Stand in for the compiled CUDA probe. Its discovery result
                    # decides the branch; building the worker is still simulated.
                    compiler = bin_dir / 'c++'
                    compiler.write_text("#!/bin/sh\nfor arg do output=$arg; done\n"
                                        "printf '#!/bin/sh\\nexit %d\\n' \"$PROBE_STATUS\" > \"$output\"\n"
                                        'chmod +x "$output"\n')
                    compiler.chmod(0o755)
                    env['PROBE_STATUS'] = '2' if cuda_probe_unavailable or cuda_unavailable else '0'
                if prepare_vulkan:
                    source = home / 'nvidia_icd.json'
                    alternate_source = home / 'nvidia_icd_alternate.json'
                    if not no_nvidia_icd:
                        source.write_text('invalid' if preparation_fails else json.dumps({
                            'ICD': {'library_path': 'libGLX_nvidia.so.0', 'api_version': '1.4.312'}}))
                    prepare = (Path(deploy.__file__).parent / 'prepare_vulkan.sh').read_text()
                    prepare = prepare.replace('/etc/os-release', '/dev/null')
                    prepare = prepare.replace(
                        "sources = (Path('/etc/vulkan/icd.d/nvidia_icd.json'), Path('/usr/share/vulkan/icd.d/nvidia_icd.json'))",
                        f'sources = (Path({str(source)!r}), Path({str(alternate_source)!r}))')
                    files['_zLab/prepare_vulkan.sh'] = prepare.encode()
                    loader = home / 'libOpenCL.so.1'
                    if has_toolkit and generator_case != 'existing-make':
                        loader.touch()
                    dpkg_query = bin_dir / 'dpkg-query'
                    dpkg_query.write_text('''#!/bin/sh
for arg do package=$arg; done
[ "$package" = ocl-icd-libopencl1:amd64 ] && [ "$FAKE_GENERATOR" != make ] && printf installed
''')
                    dpkg_query.chmod(0o755)
                script = deploy.REMOTE_BUILD
                # Model the image layout in the test's private directory.
                script = script.replace('/usr/local/cuda/bin/nvcc', shlex.quote(str(nvcc)))
                if prepare_vulkan:
                    script = script.replace('/usr/lib/x86_64-linux-gnu/libOpenCL.so.1', shlex.quote(str(loader)))
                destination = home / 'managed'
                data = fixture_archive(files)
                digest = hashlib.sha256(data).hexdigest()
                revision = revision_path(destination, data, mode, profile, script)
                code = 'BUILD = ' + repr(script) + '\nRESOURCES = ' + repr(deploy.RESOURCE_RECEIPT) + '\n' + remote_wrapper(destination)
                run = subprocess.run([sys.executable, '-c', code, digest, mode, profile, str(len(data))],
                                     input=data, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env, timeout=20)
                output = run.stdout.decode()
                if cuda_unavailable:
                    self.assertNotEqual(run.returncode, 0, output)
                    self.assertIn("CUDA device discovery failed inside the worker's no-socket boundary", output)
                    self.assertNotIn('PUMP_LAB_STAGE=configure', output)
                    self.assertFalse(log.exists())
                    self.assertFalse((revision / '.worker-receipt.json').exists())
                    continue
                self.assertEqual(run.returncode, 0, output)
                expected_stages = ['upload', 'unpack', 'environment']
                if prepare_vulkan or mode == 'native-cpu':
                    expected_stages.append('dependencies')
                expected_stages.extend(('configure', 'build-plan', 'compile', 'check'))
                self.assertEqual([line.partition('=')[2] for line in output.splitlines()
                                  if line.startswith('PUMP_LAB_STAGE=')], expected_stages)
                flags = log.read_text()
                backend = 'cpu' if mode == 'native-cpu' else 'vulkan' if vulkan else 'cuda'
                jobs = {'vulkan': 12, 'cuda': 8, 'cpu': 24}[backend]
                selected_generator = 'Unix Makefiles' if generator_case != 'ninja' else 'Ninja'
                self.assertIn(f'-G {selected_generator}', flags)
                self.assertIn(f'--build build/lab --parallel {jobs} --target ', flags)
                self.assertIn('-DDATAPUMP_COMPILER_CACHE=ON', flags)
                if mode == 'native-cpu':
                    self.assertIn('-DDATAPUMP_TRIAD_TENSOR=OFF', flags)
                    self.assertIn('-DDATAPUMP_TRIAD_VULKAN=OFF', flags)
                    self.assertIn('--target datapump-worker triad_receiver_probe', flags)
                    if native_prepared:
                        self.assertFalse((home / 'apt.log').exists())
                    else:
                        self.assertIn('build-essential', (home / 'apt.log').read_text())
                        self.assertIn('PUMP_LAB_MEASURE=apt-update ', output)
                        self.assertIn('PUMP_LAB_MEASURE=apt-install ', output)
                    self.assertTrue((revision / 'build/lab/triad_receiver_probe').is_file())
                    self.assertIn('PUMP_LAB_DEVICE=CPU-only worker', output)
                else:
                    self.assertNotIn('triad_receiver_probe', flags)
                self.assertIn(f'PUMP_LAB_BUILD_JOBS={jobs}\n', output)
                self.assertIn(f'PUMP_LAB_BUILD_GENERATOR={selected_generator}', output)
                self.assertIn('PUMP_LAB_CXX_COMPILER=/usr/bin/c++', output)
                if generator_case == 'make':
                    self.assertIn('PUMP_LAB_CXX_COMPILER_ID=unknown', output)
                    self.assertIn('PUMP_LAB_CXX_COMPILER_VERSION=unknown', output)
                    self.assertIn('PUMP_LAB_COMPILER_CACHE=unavailable-or-disabled', output)
                else:
                    self.assertIn('PUMP_LAB_CXX_COMPILER_ID=GNU', output)
                    self.assertIn('PUMP_LAB_CXX_COMPILER_VERSION=14.2.0', output)
                    self.assertIn('PUMP_LAB_COMPILER_CACHE=ccache', output)
                measured_stages = ['configure', 'compile']
                if prepare_vulkan:
                    measured_stages += ['dependencies']
                for stage in measured_stages:
                    metric = next(line for line in output.splitlines()
                                  if line.startswith(f'PUMP_LAB_MEASURE={stage} '))
                    self.assertRegex(metric, r'wall_seconds=[0-9.]+ child_user_cpu_seconds=[0-9.]+ '
                                     r'child_system_cpu_seconds=[0-9.]+ child_peak_rss_bytes=[0-9]+')
                receipt = json.loads((revision / '.worker-receipt.json').read_text())
                self.assertEqual(receipt['request']['mode'], mode)
                self.assertEqual(receipt['backend'], backend)
                if mode == 'native-cpu':
                    self.assertEqual(receipt['probe_sha256'], hashlib.sha256(
                        (revision / 'build/lab/triad_receiver_probe').read_bytes()).hexdigest())
                if mode == 'vulkan' or not has_toolkit:
                    self.assertFalse((revision / 'build/lab/probe-cuda-worker').exists())
                self.assertIn(f'PUMP_LAB_BUILD_JOBS={jobs}', receipt['text'].splitlines())
                self.assertIn(f'PUMP_LAB_BUILD_GENERATOR={selected_generator}', receipt['text'].splitlines())
                self.assertTrue(any(line.startswith('PUMP_LAB_MEASURE=configure ')
                                    for line in receipt['text'].splitlines()))
                self.assertIn('PUMP_LAB_MODE=' + backend, output)
                self.assertIn('PUMP_LAB_PROFILE=' + profile, output)
                self.assertIn('PUMP_LAB_RECEIPT_SCOPE=deployment SSH process; worker execution not established', output)
                self.assertIn('PUMP_LAB_CPU_MODEL=', output)
                self.assertIn('PUMP_LAB_CPU_MODEL_SCOPE=first reported processor', output)
                self.assertRegex(output, r'PUMP_LAB_KERNEL_MEMORY_TOTAL_BYTES=(?:[0-9]+|unavailable)')
                self.assertIn('PUMP_LAB_CGROUP_SCOPE=visible ancestors only; hidden limits may be tighter', output)
                self.assertRegex(output, r'PUMP_LAB_CPU_AFFINITY_LOGICAL=(?:[0-9]+|unavailable)')
                self.assertRegex(output, r'PUMP_LAB_CGROUP_MEMORY_LIMIT_BYTES=(?:[0-9]+|unavailable|unlimited)')
                self.assertRegex(output, r'PUMP_LAB_CGROUP_CPU_QUOTA_CORES=(?:[0-9/]+|unavailable|unlimited)')
                if profile == 'live':
                    self.assertIn('-DCMAKE_PROJECT_DataPump_INCLUDE=' + str(revision) + '/_zLab/audio/inject.cmake', flags)
                    self.assertIn('--target datapump-lab-worker', flags)
                else:
                    self.assertNotIn('CMAKE_PROJECT_DataPump_INCLUDE', flags)
                    self.assertIn('--target datapump-worker', flags)
                self.assertRegex(output, r'PUMP_LAB_WORKER_SHA256=[0-9a-f]{64}')
                if backend == 'cuda':
                    self.assertIn('PUMP_LAB_DEVICE=fake GPU', output)
                    self.assertIn('PUMP_LAB_GPU_VISIBLE_MEMORY_BYTES=12345678', output)
                    self.assertIn('PUMP_LAB_GPU_VISIBLE_UUID=MIG-fake-uuid', output)
                    self.assertIn('PUMP_LAB_GPU_PARTITION_STATUS=MIG indicated by UUID', output)
                    self.assertIn('PUMP_LAB_GPU_INVENTORY=', output)
                    self.assertIn('PUMP_LAB_TORCH=fake', output)
                    self.assertIn('PUMP_LAB_CUDA=fake', output)
                    self.assertIn('-DDATAPUMP_TRIAD_TENSOR=ON', flags)
                    self.assertIn('-DDATAPUMP_TRIAD_TENSOR_REQUIRE_CUDA=ON', flags)
                    self.assertIn('-DCMAKE_CUDA_ARCHITECTURES=120', flags)
                    self.assertIn('-DCMAKE_CUDA_COMPILER=' + str(nvcc), flags)
                    self.assertIn('-DCUDA_TOOLKIT_ROOT_DIR=' + str(toolkit), flags)
                    self.assertIn('-DCUDAToolkit_ROOT=' + str(toolkit), flags)
                    configure_commands = [line for line in flags.splitlines() if line.startswith('-S ')]
                    self.assertEqual(len(configure_commands), 2 if configure_fails else 1)
                    expected_vulkan = mode == 'gpu' and not (preparation_fails or configure_fails)
                    self.assertIn('-DDATAPUMP_TRIAD_VULKAN=' + ('ON' if expected_vulkan else 'OFF'),
                                  configure_commands[-1])
                    self.assertIn('-DDATAPUMP_TRIAD_VULKAN_REQUIRE_DEVICE=OFF', configure_commands[-1])
                    if configure_fails:
                        self.assertIn('-DDATAPUMP_TRIAD_VULKAN=ON', configure_commands[0])
                    status = ('compiled; device discovery pending' if expected_vulkan else
                              'unavailable: optional Vulkan preparation failed' if preparation_fails else
                              'unavailable: combined CUDA and Vulkan configuration failed' if configure_fails else
                              'not selected')
                    self.assertIn(f'PUMP_LAB_VULKAN={status}', receipt['text'].splitlines())
                    manifest = revision / 'build/lab/nvidia-headless-icd.json'
                    self.assertEqual(manifest.exists(), mode == 'gpu' and not (no_nvidia_icd or preparation_fails))
                    if expected_vulkan and not no_nvidia_icd:
                        self.assertEqual(manifest.stat().st_mode & 0o777, 0o600)
                        self.assertEqual(json.loads(manifest.read_text())['ICD']['library_path'], 'libEGL_nvidia.so.0')
                else:
                    self.assertIn('-DDATAPUMP_TRIAD_TENSOR=OFF', flags)
                    if backend == 'cpu':
                        self.assertIn('-DDATAPUMP_TRIAD_VULKAN=OFF', flags)
                        self.assertNotIn('-DDATAPUMP_TRIAD_VULKAN=ON', flags)
                    else:
                        self.assertIn('-DDATAPUMP_TRIAD_VULKAN=ON', flags)
                        self.assertIn('-DDATAPUMP_TRIAD_VULKAN_REQUIRE_DEVICE=ON', flags)
                        self.assertNotIn('-DDATAPUMP_TRIAD_VULKAN=OFF', flags)
                        self.assertIn('PUMP_LAB_DEVICE=Vulkan support compiled (runtime device selection pending)', output)
                        expected_loader = str(loader) if has_toolkit and generator_case == 'ninja' else ''
                        self.assertIn('-DDATAPUMP_TRIAD_OPENCL_LOADER_PATH=' + expected_loader, flags.split())
                        manifest = revision / 'build/lab/nvidia-headless-icd.json'
                        vendors = manifest.parent / 'nvidia-opencl-vendors'
                        if no_nvidia_icd:
                            self.assertFalse(manifest.exists())
                            self.assertFalse(vendors.exists())
                            strict = subprocess.run(['sh', '_zLab/prepare_vulkan.sh'], cwd=revision, env=env,
                                                     capture_output=True, timeout=5)
                            self.assertNotEqual(strict.returncode, 0)
                            self.assertIn(b'Missing NVIDIA Vulkan ICD manifest', strict.stderr)
                            optional_env = dict(env, PUMP_LAB_OPTIONAL_NVIDIA_ICD='1')
                            optional = subprocess.run(['sh', '_zLab/prepare_vulkan.sh'], cwd=revision,
                                                      env=optional_env, capture_output=True, timeout=5)
                            self.assertEqual(optional.returncode, 0, optional.stderr)
                        else:
                            self.assertEqual(manifest.stat().st_mode & 0o777, 0o600)
                            self.assertEqual(json.loads(manifest.read_text())['ICD'],
                                             {'library_path': 'libEGL_nvidia.so.0', 'api_version': '1.4.312'})
                            self.assertEqual(vendors.stat().st_mode & 0o777, 0o700)
                            self.assertEqual((vendors / 'nvidia.icd').read_text(), 'libnvidia-opencl.so.1\n')
                            self.assertEqual((vendors / 'nvidia.icd').stat().st_mode & 0o777, 0o600)
                            original = manifest.read_bytes()
                            resumed = subprocess.run(['sh', '_zLab/prepare_vulkan.sh'], cwd=revision, env=env,
                                                     capture_output=True, timeout=5)
                            self.assertEqual(resumed.returncode, 0, resumed.stderr)
                            self.assertEqual(manifest.read_bytes(), original)
                            source.write_text(json.dumps({'ICD': {'library_path': 'libGLX_nvidia.so.0',
                                                                    'api_version': '1.4.313'}}))
                            incompatible = subprocess.run(['sh', '_zLab/prepare_vulkan.sh'], cwd=revision, env=env,
                                                          capture_output=True, timeout=5)
                            self.assertNotEqual(incompatible.returncode, 0)
                            self.assertIn(b'manifest does not match', incompatible.stderr)
                            self.assertEqual(manifest.read_bytes(), original)
                            self.assertEqual(list(manifest.parent.glob('.icd-*')), [])

    def test_runtime_cgroup_v2_hierarchical_limits(self):
        namespace = {'__name__': 'receipt_test'}
        exec(deploy.RESOURCE_RECEIPT, namespace)
        proc = self.root / 'proc'
        (proc / 'self').mkdir(parents=True)
        (proc / 'meminfo').write_text('MemTotal: 12345 kB\n')
        self.assertEqual(namespace['memory_total'](proc), str(12345 * 1024))
        group = self.root / 'cgroup with space'
        child = group / 'parent' / 'child'
        child.mkdir(parents=True)
        mount = str(group).replace(' ', r'\040')
        (proc / 'self/cgroup').write_text('0::/parent/child\n')
        (proc / 'self/mountinfo').write_text(
            f'1 0 0:1 / {mount} rw - cgroup2 cgroup rw\n')
        for directory, mem, cpu in ((group, '1000', '200000 100000'),
                                     (group / 'parent', '400', 'max 100000'),
                                     (child, '700', '75000 100000')):
            (directory / 'memory.max').write_text(mem)
            (directory / 'cpu.max').write_text(cpu)
        self.assertEqual(namespace['cgroup_limit'](proc, 'memory'), '400')
        self.assertEqual(namespace['cgroup_limit'](proc, 'cpu'), '3/4')
        (group / 'parent' / 'memory.max').unlink()
        self.assertEqual(namespace['cgroup_limit'](proc, 'memory'), 'unavailable')
        for directory in (group, group / 'parent', child):
            (directory / 'memory.max').write_text('max')
        self.assertEqual(namespace['cgroup_limit'](proc, 'memory'), 'unlimited')

    def test_vulkan_system_icd_lookup_follows_regular_symlinks_and_skips_nonregular_paths(self):
        original = (Path(deploy.__file__).parent / 'prepare_vulkan.sh').read_text()
        source_pair = "sources = (Path('/etc/vulkan/icd.d/nvidia_icd.json'), Path('/usr/share/vulkan/icd.d/nvidia_icd.json'))"
        optional_env = dict(os.environ, PUMP_LAB_OPTIONAL_NVIDIA_ICD='1')
        content = json.dumps({'ICD': {'library_path': 'libGLX_nvidia.so.0',
                                      'api_version': '1.4.312'}})

        for name in ('regular-symlink', 'nonregular-alternate', 'only-nonregular'):
            with self.subTest(case=name):
                root = self.root / name
                root.mkdir()
                first, second = root / 'system-first.json', root / 'system-second.json'
                source = original.replace('/etc/os-release', '/dev/null')
                source = source.replace(source_pair,
                                        f'sources = (Path({str(first)!r}), Path({str(second)!r}))')
                script = root / 'prepare_vulkan.sh'
                script.write_text(source)
                if name == 'regular-symlink':
                    target = root / 'installed-driver-manifest.json'
                    target.write_text(content)
                    first.symlink_to(target)
                else:
                    first.mkdir()
                    if name == 'nonregular-alternate':
                        second.write_text(content)

                result = subprocess.run(['sh', str(script)], cwd=root, env=optional_env,
                                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=5)
                if name == 'only-nonregular':
                    self.assertNotEqual(result.returncode, 0, result.stdout.decode())
                    self.assertIn(b'Unsafe or unreadable NVIDIA Vulkan ICD manifest', result.stdout)
                else:
                    self.assertEqual(result.returncode, 0, result.stdout.decode())
                    manifest = root / 'build/lab/nvidia-headless-icd.json'
                    self.assertEqual(json.loads(manifest.read_text())['ICD']['api_version'], '1.4.312')

    def test_vulkan_packages_use_signed_indices_with_base_universe_as_fallback(self):
        os_release = self.root / 'os-release'
        os_release.write_text('ID=ubuntu\nVERSION_CODENAME=noble\n')
        icd = self.root / 'nvidia_icd.json'
        icd.write_text(json.dumps({'ICD': {'library_path': 'libGLX_nvidia.so.0',
                                          'api_version': '1.4.312'}}))
        bin_dir = self.root / 'bin'
        bin_dir.mkdir()
        for command, body in (
            ('dpkg', 'printf \'%s\\n\' "${LAB_TEST_ARCH:-amd64}"\n'),
            ('dpkg-query', '''for arg do package=$arg; done
[ "$package" = ocl-icd-libopencl1:amd64 ] && [ "$LAB_TEST_APT_SCENARIO" = opencl-present ] && printf installed
'''),
            ('apt-get', r'''
set -eu
while [ "$1" = -o ]; do
    case "$2" in
        Dir::Etc::sourcelist=*) source=${2#*=} ;;
        Dir::State::lists=*) lists=${2#*=} ;;
    esac
    shift 2
done
printf '%s\n' "$*"
cat "$source"
case "$LAB_TEST_APT_SCENARIO:$1" in
    fallback*:--simulate|ninja-fallback:--simulate|update-fails:update) exit 100 ;;
esac
case "$LAB_TEST_APT_SCENARIO:$1:$(cat "$source")" in
    mirror-fallback:update:*https://archive.ubuntu.com/ubuntu*) exit 100 ;;
esac
if [ "$1" = update ]; then
    if [ -e "$lists/test-updated" ]; then
        if [ "$LAB_TEST_APT_SCENARIO" = fallback-update-fails ]; then exit 100; fi
        echo 'Reusing downloaded lists'
    fi
    touch "$lists/test-updated"
fi
'''),
        ):
            helper = bin_dir / command
            helper.write_text('#!/bin/sh\n' + body)
            helper.chmod(0o755)
        for command in ('sh', 'mktemp', 'chmod', 'mkdir', 'rm', 'cat', 'touch', 'timeout'):
            (bin_dir / command).symlink_to(shutil.which(command))
        (bin_dir / 'python3').symlink_to(sys.executable)
        script = (Path(deploy.__file__).parent / 'prepare_vulkan.sh').read_text()
        script = script.replace('/etc/os-release', shlex.quote(str(os_release)))
        script = script.replace(
            "sources = (Path('/etc/vulkan/icd.d/nvidia_icd.json'), Path('/usr/share/vulkan/icd.d/nvidia_icd.json'))",
            f'sources = (Path({str(icd)!r}), Path({str(self.root / "alternate_nvidia_icd.json")!r}))')
        signed_source = ('deb [arch=amd64 target=Packages signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] '
                         'https://archive.ubuntu.com/ubuntu ')
        fast_sources = [signed_source + suite for suite in
                        ('noble main', 'noble-updates main universe', 'noble-security main universe')]
        full_sources = [*fast_sources, signed_source + 'noble universe']
        security_sources = [line.replace('archive.ubuntu.com', 'security.ubuntu.com') for line in fast_sources]
        mirror_retry = 'PUMP_LAB_STAGE=dependency-mirror'
        packages = 'libvulkan-dev glslang-dev glslang-tools spirv-tools'
        packages_with_ninja = packages + ' ninja-build'
        packages_with_opencl = packages + ' opencl-c-headers'
        update = 'update --error-on=any'
        simulate = f'--simulate install --no-install-recommends --no-remove {packages}'
        install = f'install --no-install-recommends --no-remove -y {packages}'
        for scenario, exit_code, expected in (
            ('fast', 0, [update, *fast_sources, simulate, *fast_sources, install, *fast_sources]),
            ('fallback', 0, [update, *fast_sources, simulate, *fast_sources, update, *full_sources,
                             'Reusing downloaded lists', install, *full_sources]),
            ('update-fails', 100, [update, *fast_sources, mirror_retry, update, *security_sources]),
            ('mirror-fallback', 0, [update, *fast_sources, mirror_retry, update, *security_sources,
                                    simulate, *security_sources, install, *security_sources]),
            ('fallback-update-fails', 100, [update, *fast_sources, simulate, *fast_sources,
                                           update, *full_sources]),
            ('ninja-fallback', 0, [update, *fast_sources,
                                   f'--simulate install --no-install-recommends --no-remove {packages_with_ninja}',
                                   *fast_sources, update, *full_sources, 'Reusing downloaded lists',
                                   f'install --no-install-recommends --no-remove -y {packages_with_ninja}',
                                   *full_sources]),
            ('opencl-present', 0, [update, *fast_sources,
                                   f'--simulate install --no-install-recommends --no-remove {packages_with_opencl}',
                                   *fast_sources, f'install --no-install-recommends --no-remove -y {packages_with_opencl}',
                                   *fast_sources]),
            ('opencl-missing', 0, [update, *fast_sources,
                                   f'--simulate install --no-install-recommends --no-remove {packages_with_opencl} ocl-icd-libopencl1:amd64',
                                   *fast_sources,
                                   f'install --no-install-recommends --no-remove -y {packages_with_opencl} ocl-icd-libopencl1:amd64',
                                   *fast_sources]),
        ):
            with self.subTest(scenario=scenario):
                ninja = bin_dir / 'ninja'
                if scenario == 'ninja-fallback':
                    ninja.unlink(missing_ok=True)
                else:
                    ninja.write_text('#!/bin/sh\nexit 0\n')
                    ninja.chmod(0o755)
                nvcc = bin_dir / 'nvcc'
                if scenario.startswith('opencl-'):
                    nvcc.write_text('#!/bin/sh\nexit 0\n')
                    nvcc.chmod(0o755)
                else:
                    nvcc.unlink(missing_ok=True)
                run = subprocess.run(['sh', '-s'], input=script, text=True, cwd=self.root,
                                     env={**os.environ, 'PATH': str(bin_dir),
                                          'LAB_TEST_APT_SCENARIO': scenario},
                                     capture_output=True, timeout=5)
                self.assertEqual(run.returncode, exit_code, run.stderr)
                self.assertEqual(run.stdout.splitlines(), expected)

        # The package resolver is intentionally limited to Ubuntu Noble amd64.
        for codename, architecture in (('focal', 'amd64'), ('noble', 'arm64')):
            os_release.write_text(f'ID=ubuntu\nVERSION_CODENAME={codename}\n')
            run = subprocess.run(['sh', '-s'], input=script, text=True, cwd=self.root,
                                 env={**os.environ, 'PATH': str(bin_dir), 'LAB_TEST_ARCH': architecture,
                                      'LAB_TEST_APT_SCENARIO': 'unsupported-image'},
                                 capture_output=True, timeout=5)
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertEqual(run.stdout, '')

    def test_remote_wrapper_refreshes_source_and_builder_on_one_host(self):
        import fcntl
        destination = self.root / 'managed'
        build = """set -eu
echo build >> attempts
tar -xzf source.tar.gz
test "${FAIL_BUILD:-no}" = no
mkdir -p build/lab
printf '#!/bin/sh\nexit 0\n' > build/lab/datapump-worker
chmod +x build/lab/datapump-worker
echo PUMP_LAB_MODE=vulkan
printf 'PUMP_LAB_WORKER_SHA256='
sha256sum build/lab/datapump-worker | cut -d ' ' -f 1
"""
        relay = {'_zLab/worker_relay.py': b'# original relay\n'}
        first = fixture_archive({**relay, 'retired-modem.cpp': b'old'})
        second = fixture_archive({**relay, 'new-modem.cpp': b'current'})
        first_dir = revision_path(destination, first, 'gpu', 'simulation', build)
        second_dir = revision_path(destination, second, 'gpu', 'simulation', build)
        current = destination / 'current'

        def invoke(archive, builder=build, fail=False, payload=None, mode='gpu'):
            code = ('BUILD = ' + repr(builder) + "\nRESOURCES = \"print('fresh resources')\"\n"
                    + remote_wrapper(destination))
            return subprocess.run([sys.executable, '-c', code, hashlib.sha256(archive).hexdigest(),
                                   mode, 'simulation', str(len(archive))],
                                  input=archive if payload is None else payload,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=10,
                                  env=dict(os.environ, FAIL_BUILD='yes' if fail else 'no'))

        installed = invoke(first)
        self.assertEqual(installed.returncode, 0, installed.stdout)
        self.assertEqual(current.resolve(strict=True), first_dir)
        self.assertEqual((destination / 'build/lab/datapump-worker').resolve(strict=True),
                         first_dir / 'build/lab/datapump-worker')
        self.assertEqual((destination / '_zLab/worker_relay.py').resolve(strict=True),
                         first_dir / '_zLab/worker_relay.py')

        reused = invoke(first)
        self.assertEqual(reused.returncode, 0, reused.stdout)
        self.assertIn(b'PUMP_LAB_STAGE=reuse', reused.stdout)
        self.assertIn(b'fresh resources', reused.stdout)
        self.assertEqual((first_dir / 'attempts').read_text(), 'build\n')

        for payload in [b'short', bytes(len(second))]:
            result = invoke(second, payload=payload)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(current.resolve(strict=True), first_dir)
            self.assertEqual(list(destination.rglob('.upload-*')), [])
        result = invoke(second, fail=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse((second_dir / '.worker-receipt.json').exists())
        self.assertEqual(current.resolve(strict=True), first_dir)

        with (second_dir / '.run.lock').open('a') as busy:
            fcntl.flock(busy, fcntl.LOCK_SH)
            blocked = invoke(second)
            self.assertNotEqual(blocked.returncode, 0, blocked.stdout)
            self.assertFalse((second_dir / '.worker-receipt.json').exists())
            self.assertEqual(current.resolve(strict=True), first_dir)
        with (first_dir / '.run.lock').open('a') as running:
            fcntl.flock(running, fcntl.LOCK_SH)
            # Reuse the running version, then publish a changed version
            # while the existing session still holds its original files.
            self.assertIn(b'PUMP_LAB_STAGE=reuse', invoke(first).stdout)
            resumed = invoke(second)
            self.assertEqual((first_dir / 'retired-modem.cpp').read_bytes(), b'old')
            self.assertEqual((first_dir / '_zLab/worker_relay.py').read_bytes(), relay['_zLab/worker_relay.py'])
        self.assertEqual(resumed.returncode, 0, resumed.stdout)
        self.assertNotIn(b'PUMP_LAB_STAGE=reuse', resumed.stdout)
        self.assertEqual(current.resolve(strict=True), second_dir)
        self.assertFalse((second_dir / 'retired-modem.cpp').exists())
        self.assertEqual((second_dir / 'new-modem.cpp').read_bytes(), b'current')
        self.assertEqual((second_dir / 'attempts').read_text(), 'build\nbuild\n')

        changed_builder = build + '\n# changed build settings\n'
        third_dir = revision_path(destination, second, 'gpu', 'simulation', changed_builder)
        updated = invoke(second, builder=changed_builder)
        self.assertEqual(updated.returncode, 0, updated.stdout)
        self.assertNotIn(b'PUMP_LAB_STAGE=reuse', updated.stdout)
        self.assertNotEqual(third_dir, second_dir)
        self.assertEqual(current.resolve(strict=True), third_dir)
        self.assertEqual((third_dir / 'attempts').read_text(), 'build\n')

        # A selected backend is part of the deployment identity, even when
        # both modes successfully build Vulkan on this host.
        same_backend = invoke(second, mode='vulkan')
        self.assertEqual(same_backend.returncode, 0, same_backend.stdout)
        self.assertEqual(current.resolve(strict=True),
                         revision_path(destination, second, 'vulkan', 'simulation', build))

    def test_remote_wrapper_never_reuses_damaged_or_incompatible_revision(self):
        destination = self.root / 'managed'
        build = """set -eu
tar -xzf source.tar.gz
mkdir -p build/lab
printf '#!/bin/sh\nexit 0\n' > build/lab/datapump-worker
chmod +x build/lab/datapump-worker
echo PUMP_LAB_MODE=vulkan
"""
        data = fixture_archive({'_zLab/worker_relay.py': b'relay'})
        digest = hashlib.sha256(data).hexdigest()
        code = 'BUILD = ' + repr(build) + "\nRESOURCES = ''\n" + remote_wrapper(destination)
        revision = revision_path(destination, data, 'gpu', 'simulation', build)
        receipt_path = revision / '.worker-receipt.json'

        def invoke():
            return subprocess.run([sys.executable, '-c', code, digest, 'gpu', 'simulation', str(len(data))],
                                  input=data, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=5)

        initial = invoke()
        self.assertEqual(initial.returncode, 0, initial.stdout)
        receipt = json.loads(receipt_path.read_text())
        for path, replacement in ((revision / 'build/lab/datapump-worker', b'changed worker'),
                                  (revision / '_zLab/worker_relay.py', b'changed relay'),
                                  (receipt_path, json.dumps({**receipt, 'backend': 'cpu'}).encode())):
            with self.subTest(path=path.name):
                saved = path.read_bytes()
                path.write_bytes(replacement)
                result = invoke()
                self.assertNotEqual(result.returncode, 0, result.stdout)
                self.assertNotIn(b'PUMP_LAB_STAGE=reuse', result.stdout)
                self.assertEqual(path.read_bytes(), replacement)
                path.write_bytes(saved)
        receipt_path.unlink()
        orphaned = invoke()
        self.assertNotEqual(orphaned.returncode, 0, orphaned.stdout)
        self.assertFalse(receipt_path.exists())

    def test_remote_wrapper_preserves_existing_flat_deployment(self):
        destination = self.root / 'managed-vulkan'
        data = fixture_archive({'_zLab/worker_relay.py': b'new relay'})
        digest = hashlib.sha256(data).hexdigest()
        destination.mkdir(mode=0o700)
        flat_worker = destination / 'build/lab/datapump-worker'
        flat_worker.parent.mkdir(parents=True)
        flat_worker.write_bytes(b'old worker')
        flat_relay = destination / '_zLab/worker_relay.py'
        flat_relay.parent.mkdir()
        flat_relay.write_bytes(b'old relay')
        old_request = {'source': digest, 'mode': 'vulkan', 'profile': 'simulation',
                       'builder': 'e1e3dd5cf08bf30ebb9375f8453b3cd5a5902f61e1b753241b4b91c49e64ad4c'}
        marker = destination / '.deployment.json'
        marker.write_text(json.dumps(old_request))
        marker.chmod(0o600)
        flat_receipt = destination / '.worker-receipt.json'
        flat_receipt.write_text(json.dumps({'request': old_request, 'text': 'PUMP_LAB_MODE=vulkan',
                                           'backend': 'vulkan', 'worker_sha256': hashlib.sha256(b'old worker').hexdigest()}))
        flat_receipt.chmod(0o600)
        original = {path: path.read_bytes() for path in (flat_worker, flat_relay, marker, flat_receipt)}
        build = """set -eu
tar -xzf source.tar.gz
mkdir -p build/lab
printf '#!/bin/sh\nexit 0\n' > build/lab/datapump-worker
chmod +x build/lab/datapump-worker
echo PUMP_LAB_MODE=vulkan
"""
        code = 'BUILD = ' + repr(build) + "\nRESOURCES = ''\n" + remote_wrapper(destination)
        for reuse in (False, True):
            result = subprocess.run([sys.executable, '-c', code, digest, 'vulkan', 'simulation', str(len(data))],
                                    input=data, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=5)
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertEqual(b'PUMP_LAB_STAGE=reuse' in result.stdout, reuse)
            for path, expected in original.items():
                self.assertEqual(path.read_bytes(), expected)
            self.assertEqual((destination / 'current/_zLab/worker_relay.py').read_bytes(), b'new relay')

    def test_remote_wrapper_rejects_unmanaged_or_redirected_directory(self):
        data = b'x'
        digest = hashlib.sha256(data).hexdigest()
        for unsafe in ('unmanaged', 'symlink-root', 'symlink-revisions'):
            with self.subTest(unsafe=unsafe):
                destination = self.root / unsafe
                other = self.root / ('other-' + unsafe)
                other.mkdir(mode=0o700)
                if unsafe == 'symlink-root':
                    destination.symlink_to(other, target_is_directory=True)
                else:
                    destination.mkdir(mode=0o700)
                if unsafe == 'symlink-revisions':
                    marker = destination / '.deployment.json'
                    marker.write_text(json.dumps({'layout': 2, 'profile': 'simulation'}))
                    marker.chmod(0o600)
                    (destination / 'revisions').symlink_to(other, target_is_directory=True)
                code = "BUILD = ''\nRESOURCES = ''\n" + remote_wrapper(destination)
                result = subprocess.run([sys.executable, '-c', code, digest, 'gpu', 'simulation', str(len(data))],
                                        input=data, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=5)
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(list(other.iterdir()), [])
                self.assertFalse((destination / 'current').exists())

    def test_remote_wrapper_rejects_unexpected_built_backend(self):
        destination = self.root / 'managed'
        script = remote_wrapper(destination)
        build = '''set -eu
mkdir -p build/lab _zLab
printf 'relay' > _zLab/worker_relay.py
printf '#!/bin/sh\nexit 0\n' > build/lab/datapump-worker
chmod +x build/lab/datapump-worker
echo "PUMP_LAB_MODE=$REPORTED_BACKEND"
'''
        code = 'BUILD = ' + repr(build) + "\nRESOURCES = ''\n" + script
        data = b'archive'
        digest = hashlib.sha256(data).hexdigest()
        for requested, reported in (('gpu', 'cpu'), ('cuda', 'vulkan'), ('vulkan', 'cuda')):
            with self.subTest(requested=requested, reported=reported):
                result = subprocess.run([sys.executable, '-c', code, digest, requested, 'simulation', str(len(data))],
                                        input=data, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=5,
                                        env=dict(os.environ, REPORTED_BACKEND=reported))
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(b'Build did not return a complete deployment receipt', result.stdout)
                self.assertFalse((revision_path(destination, data, requested, 'simulation', build) /
                                  '.worker-receipt.json').exists())
                shutil.rmtree(destination)

    def test_remote_wrapper_keeps_running_build_locked(self):
        import fcntl
        destination = self.root / 'managed'
        destination.mkdir(mode=0o700)
        script = remote_wrapper(destination)
        code = "BUILD = ''\nRESOURCES = ''\n" + script
        with (destination / '.deploy.lock').open('w') as lock:
            os.fchmod(lock.fileno(), 0o600)
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            result = subprocess.run([sys.executable, '-c', code, '0' * 64, 'gpu', 'simulation', '1'],
                                    input=b'x', stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=5)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b'already running', result.stdout)
        self.assertFalse((destination / 'source.tar.gz').exists())

    def test_remote_wrapper_drains_output_before_large_script_is_consumed(self):
        destination = self.root / 'managed'
        script = remote_wrapper(destination)
        # Force small stdout pipes, and emit more than their capacity before
        # the shell consumes the rest of its script. A synchronous stdin pipe
        # write would deadlock against this early output.
        script = script.replace('pass_fds=(lock, run_lock)', 'pass_fds=(lock, run_lock), pipesize=4096')
        build = "python3 -c 'print(\"x\" * 65536)'\n" + '# padding\n' * 2000 + '''
mkdir -p build/lab _zLab
printf 'relay' > _zLab/worker_relay.py
printf '#!/bin/sh\nexit 0\n' > build/lab/datapump-worker
chmod +x build/lab/datapump-worker
echo PUMP_LAB_MODE=vulkan
'''
        code = 'BUILD = ' + repr(build) + "\nRESOURCES = ''\n" + script
        data = b'archive'
        digest = hashlib.sha256(data).hexdigest()
        result = subprocess.run([sys.executable, '-c', code, digest, 'gpu', 'simulation', str(len(data))],
                                input=data, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=5)
        self.assertEqual(result.returncode, 0, result.stdout[-1000:])
        self.assertIn(b'PUMP_LAB_MODE=vulkan', result.stdout)
        self.assertTrue((revision_path(destination, data, 'gpu', 'simulation', build) / '.worker-receipt.json').is_file())

    def test_gpu_receipt_fallbacks_and_no_full_device_claim(self):
        namespace = {'__name__': 'receipt_test'}
        exec(deploy.RESOURCE_RECEIPT, namespace)
        fake_torch = types.SimpleNamespace(cuda=types.SimpleNamespace(
            get_device_properties=lambda index: types.SimpleNamespace(total_memory=16000, uuid='GPU-123')))
        out = io.StringIO()
        with patch.dict(os.environ, {'PUMP_LAB_RECEIPT_MODE': 'cuda'}), \
             patch.dict(sys.modules, {'torch': fake_torch}), \
             patch.object(namespace['shutil'], 'which', return_value=None), \
             contextlib.redirect_stdout(out):
            namespace['gpu_receipts']()
        self.assertIn('PUMP_LAB_GPU_VISIBLE_MEMORY_BYTES=16000', out.getvalue())
        self.assertIn('PUMP_LAB_GPU_VISIBLE_UUID=GPU-123', out.getvalue())
        self.assertIn('PUMP_LAB_GPU_PARTITION_STATUS=unverified', out.getvalue())
        self.assertIn('PUMP_LAB_GPU_INVENTORY=unavailable', out.getvalue())
        fake_torch.cuda.get_device_properties = lambda index: (_ for _ in ()).throw(RuntimeError())
        out = io.StringIO()
        with patch.dict(os.environ, {'PUMP_LAB_RECEIPT_MODE': 'cuda'}), \
             patch.dict(sys.modules, {'torch': fake_torch}), \
             patch.object(namespace['shutil'], 'which', return_value=None), \
             contextlib.redirect_stdout(out):
            namespace['gpu_receipts']()
        self.assertIn('PUMP_LAB_GPU_VISIBLE_MEMORY_BYTES=unavailable', out.getvalue())
        self.assertIn('PUMP_LAB_GPU_VISIBLE_UUID=unavailable', out.getvalue())

    def test_runtime_cgroup_v1_limits(self):
        namespace = {'__name__': 'receipt_test'}
        exec(deploy.RESOURCE_RECEIPT, namespace)
        proc = self.root / 'proc'
        (proc / 'self').mkdir(parents=True)
        group = self.root / 'memory'
        child = group / 'batch'
        child.mkdir(parents=True)
        (proc / 'self/cgroup').write_text('8:memory:/batch\n')
        (proc / 'self/mountinfo').write_text(f'1 0 0:1 / {group} rw - cgroup cgroup rw,memory\n')
        (group / 'memory.limit_in_bytes').write_text('9223372036854771712')
        (child / 'memory.limit_in_bytes').write_text('2048')
        self.assertEqual(namespace['cgroup_limit'](proc, 'memory'), '2048')
        self.assertEqual(namespace['cgroup_limit'](proc, 'cpu'), 'unavailable')

    def test_hash_mismatch_aborts_before_extraction_or_build(self):
        (self.root / 'source.tar.gz').write_bytes(b'not the bundle')
        script = deploy.REMOTE_BUILD
        result = subprocess.run(['sh', '-s', '--', '0' * 64, 'gpu', 'simulation'], input=script, text=True, cwd=self.root,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=10)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse((self.root / 'build').exists())

    def test_remote_wrapper_requests_source_only_when_cached_archive_is_unusable(self):
        destination = self.root / 'managed-upload-gate'
        build = r'''set -eu
tar --extract --gzip --file source.tar.gz --no-same-owner --no-same-permissions
if [ "${FAIL_BUILD:-0}" = 1 ]; then exit 1; fi
mkdir -p build/lab
printf '#!/bin/sh\nexit 0\n' > build/lab/datapump-worker
chmod +x build/lab/datapump-worker
printf 'PUMP_LAB_MODE=vulkan\n'
worker_hash=$(sha256sum build/lab/datapump-worker)
printf 'PUMP_LAB_WORKER_SHA256=%s\n' "${worker_hash%% *}"
'''
        relay = {'_zLab/worker_relay.py': b'# relay fixture\n'}

        def invoke(archive, *, supplied_input, fail=False):
            digest = hashlib.sha256(archive).hexdigest()
            code = ('BUILD = ' + repr(build) + '\nRESOURCES = ' + repr("print('resource check')") + '\n'
                    + remote_wrapper(destination))
            stages = []
            sent = 0
            pipe_write = os.write

            def count_bytes(fd, chunk):
                nonlocal sent
                written = pipe_write(fd, chunk)
                sent += written
                return written

            environment = dict(os.environ, FAIL_BUILD='1' if fail else '0')
            with patch.dict(os.environ, environment, clear=True), patch.object(deploy.os, 'write', count_bytes):
                status, output = deploy._bounded_process(
                    [sys.executable, '-c', code, digest, 'gpu', 'simulation', str(len(archive))],
                    supplied_input, 10, request_input=True, on_progress=stages.append)
            return status, output.decode('utf-8', 'replace'), stages, sent

        # A new revision asks for bytes and commits a worker receipt.
        first_archive = fixture_archive({**relay, 'source.txt': b'first source'})
        status, output, stages, sent = invoke(first_archive, supplied_input=first_archive)
        self.assertEqual(status, 0, output)
        self.assertEqual(sent, len(first_archive))
        self.assertTrue(any(stage.startswith('Uploading the source bundle') for stage in stages))
        self.assertIn(f'PUMP_LAB_SOURCE_TRANSFER=bytes={len(first_archive)} ', output)
        self.assertEqual((revision_path(destination, first_archive, 'gpu', 'simulation', build)
                          / 'source.tar.gz').read_bytes(), first_archive)

        # A valid receipt returns without the client writing to the pipe.
        status, output, stages, sent = invoke(first_archive, supplied_input=first_archive)
        self.assertEqual(status, 0, output)
        self.assertEqual(sent, 0)
        self.assertTrue(any(stage.startswith('Checking the existing worker') for stage in stages))
        self.assertFalse(any(stage.startswith('Uploading the source bundle') for stage in stages))
        self.assertIn('PUMP_LAB_SOURCE_TRANSFER=bytes=0 ', output)

        # An interrupted build retains its verified archive. Resuming the
        # same request consumes no new source bytes even without a receipt.
        retry_archive = fixture_archive({**relay, 'source.txt': b'retry source'})
        retry_revision = revision_path(destination, retry_archive, 'gpu', 'simulation', build)
        status, output, stages, sent = invoke(retry_archive, supplied_input=retry_archive, fail=True)
        self.assertNotEqual(status, 0, output)
        self.assertEqual(sent, len(retry_archive))
        self.assertTrue(any(stage.startswith('Uploading the source bundle') for stage in stages))
        self.assertFalse((retry_revision / '.worker-receipt.json').exists())
        status, output, stages, sent = invoke(retry_archive, supplied_input=retry_archive)
        self.assertEqual(status, 0, output)
        self.assertEqual(sent, 0)
        self.assertFalse(any(stage.startswith('Uploading the source bundle') for stage in stages))
        self.assertIn('PUMP_LAB_SOURCE_TRANSFER=bytes=0 ', output)
        self.assertEqual((retry_revision / 'source.tar.gz').read_bytes(), retry_archive)

        # A stale or damaged archive fails the size/hash preflight and asks for
        # a fresh copy before extraction resumes.
        damaged_archive = fixture_archive({**relay, 'source.txt': b'damaged cache'})
        damaged_revision = revision_path(destination, damaged_archive, 'gpu', 'simulation', build)
        status, output, stages, sent = invoke(damaged_archive, supplied_input=damaged_archive, fail=True)
        self.assertNotEqual(status, 0, output)
        self.assertEqual(sent, len(damaged_archive))
        (damaged_revision / 'source.tar.gz').write_bytes(bytes(len(damaged_archive)))
        status, output, stages, sent = invoke(damaged_archive, supplied_input=damaged_archive)
        self.assertEqual(status, 0, output)
        self.assertEqual(sent, len(damaged_archive))
        self.assertTrue(any(stage.startswith('Uploading the source bundle') for stage in stages))
        self.assertIn(f'PUMP_LAB_SOURCE_TRANSFER=bytes={len(damaged_archive)} ', output)
        self.assertEqual((damaged_revision / 'source.tar.gz').read_bytes(), damaged_archive)


if __name__ == '__main__':
    unittest.main()

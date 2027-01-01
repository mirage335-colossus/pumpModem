#!/usr/bin/env python3
"""Compare two SONATE-2 exchange sources with the archived native model outputs."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

study = Path(__file__).resolve().parent
root = study.parents[2]
build = root / 'build/dev'
baseline = 'c2eec21b11347d1f1c41183730186837d0f321c8'
commands = subprocess.check_output(['ninja', '-t', 'commands', 'test_tunnel_sonate'],
                                   cwd=build, text=True).splitlines()
link = shlex.split(next(part for part in commands[-1].split(' && ') if ' -o test_tunnel_sonate ' in part))
libraries = link[link.index('-o')+2:]

with tempfile.TemporaryDirectory(prefix='sonate-equivalence-') as temporary:
    work = Path(temporary)
    historical = work / 'sonate.cpp'
    historical.write_bytes(subprocess.check_output(
        ['git', 'show', f'{baseline}:src/tunnel/sonate.cpp'], cwd=root))

    def compile_object(source, name):
        target = work / (name + '.o')
        subprocess.run([link[0], '-std=c++20', '-O1', '-ffp-contract=off',
                        '-I'+str(root/'include'), '-I'+str(root/'src/tunnel'),
                        '-c', source, '-o', target], cwd=build, check=True)
        return target

    probe = compile_object(study/'sonate-equivalence.cpp', 'probe')
    elements = compile_object(root/'tests/virtual_satellite_elements.cpp', 'elements')

    def exchange(source, name):
        exe = work / name
        obj = compile_object(source, name)
        subprocess.run([link[0], probe, elements, obj, '-o', exe, *libraries], cwd=build, check=True)
        data = work / (name + '-data')
        data.mkdir()
        return subprocess.check_output([exe], env=dict(os.environ, XDG_DATA_HOME=str(data)))

    old = exchange(historical, 'baseline')
    current = exchange(root/'src/tunnel/sonate.cpp', 'current')
    if len(current.splitlines()) != 57 or old != current:
        raise SystemExit('Expected 56 identical SONATE-2 exchanges plus a header')
    if (study/'sonate-equivalence.tsv').read_bytes() != current:
        raise SystemExit('Current rows differ from the archived comparison')
    print('Matched and verified 56 preserved SONATE-2 cases')

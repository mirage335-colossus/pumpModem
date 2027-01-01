"""Run the native studies from a Linux Ninja dev build. Temporary executables only."""
from pathlib import Path
import csv
import shlex
import subprocess
import sys
import tempfile

study = Path(__file__).resolve().parent
root = study.parents[2]
build = root / 'build/dev'
measurements = root / '_ref/satellite/Astra-6.3/measurements'
powers = measurements / 'ao73-power-sweep-20261228/comparison/comparison.csv'
gui = root / 'src/gui'
if len(sys.argv) != 2:
    raise SystemExit('Supply a new output directory for the native reports')
out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=False)
command = subprocess.check_output(['ninja', '-t', 'commands', 'test_satellite_link'],
                                  cwd=build, text=True).splitlines()[-1]
link = shlex.split(next(s for s in command.split(' && ') if ' -o test_satellite_link ' in s))
libs = link[link.index('-o')+2:]

def compile_probe(name, *sources):
    exe = Path(temp) / name
    subprocess.run([link[0], '-std=c++20', '-O2', '-ffp-contract=off', '-fno-fast-math',
                    '-I'+str(root/'include'), '-I'+str(gui), '-I'+str(gui/'matrix'),
                    *sources, '-o', exe, *libs], cwd=build, check=True)
    return exe

def report(name, exe, *args, data=None):
    with (out/name).open('w') as dest:
        subprocess.run([exe, *args], cwd=root, input=data, text=True, stdout=dest, check=True)

with tempfile.TemporaryDirectory() as temp:
    admission = compile_probe('admission', study/'admission.cpp')
    report('word-week.csv', admission)
    with powers.open() as f:
        rows = [r for r in csv.DictReader(f) if r['signal'] == 'DATA' and r['snr_db']]
    fields = ['nominal_w', 'tx_el_deg', 'tx_range_km', 'rx_el_deg', 'rx_range_km', 'snr_db']
    data = ''.join(' '.join(r[k] for k in fields)+'\n' for r in rows)
    report('sweep.csv', admission, '--sweep', data=data)
    report('holdouts.txt', compile_probe('holdouts', study/'holdouts.cpp'))
    report('linear.txt', compile_probe('linear', study/'linear.cpp'))
    report('fm.txt', compile_probe('fm', study/'fm.cpp'))
    report('fades.csv', compile_probe('fades', study/'fades.cpp'))

# Count whole passes. A nonempty zero footprint is the Self fallback.
def read_week(path):
    with path.open() as source:
        return list(csv.DictReader(source))

week = read_week(out/'word-week.csv')
original = read_week(study/'week.csv')
key = lambda r: (r['norad'], r['rise_unix'])
if list(map(key, week)) != list(map(key, original)):
    raise RuntimeError('Unmatched weeks')
levels = ('13', '10', '8', '6', '4', '3', '0')
def counts(rows, prefix='area', accept=bool):
    return [sum(accept(row[prefix+db]) for row in rows) for db in levels]

print('NORAD', 'passes', *levels, 'flat13 tx13 rx13 full13')
for norad in dict.fromkeys(row['norad'] for row in week):
    group = [r for r in week if r['norad'] == norad]
    print(norad, len(group), *counts(group),
          *(sum(r[k] == '1' for r in group) for k in ('flat13','tx13','rx13','full13')))
print('All', len(week), *counts(week))
print('Half footprint', *counts(week, 'area', lambda x: x == '0.5000'))
for site in ('self', 'loveland'):
    print(site, *counts(week, site, lambda x: x == '1'))
print('Prior minimum', *counts(original))

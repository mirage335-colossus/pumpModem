"""Verify shape, pooled powers, matched gain and additive-noise calibration."""
import csv
import math
import sys
from pathlib import Path

path = Path(sys.argv[1])
def rows(name):
    with (path / name).open() as source:
        yield from csv.DictReader(source, delimiter='\t')

data = {(r['trial'], r['width_Hz'], r['component'], r['interval']): r
        for r in rows('summary.tsv')}
assert len(data) == (6*4 + 8)*2*27
full = [k[:3] for k in data if k[3] == 'full']
for group in full:
    r = data[group + ('full',)]
    assert int(r['placements']) == 640
    for parts in [('even','odd'),('first448','fade96','tail96'), [f's{i}' for i in range(20)]]:
        a = [data[group + (g,)] for g in parts]
        assert sum(int(p['usable']) for p in a) == int(r['usable'])
        for value in ('mean_target','mean_flank'):
            total = sum(float(p[value])*int(p['usable']) for p in a if int(p['usable']))
            assert math.isclose(total, float(r[value])*int(r['usable']), rel_tol=1e-9)
for width in ('112.5', '187.5'):
    for component in ('upper','carrier','lower','second_upper'):
        for band in ('mean_target','mean_flank'):
            def value(name):
                return float(data[name,width,component,'full'][band])
            assert math.isclose(value('AR-1807A-0'), 64*value('AR24-n0'), rel_tol=1e-9)
    for db in (1,3):
        # Unit-variance, real white noise gives a one-sided level of 2/rate.
        expected = 10**(-54.706096156326/10) * float(width) * (10**(db/10)-1) / 64
        observed = float(data[f'AR24-n{db}-delta',width,'upper','full']['mean_flank'])
        print(f'+{db} dB, {width} Hz added flank observed {observed:.8g} '
              f'vs expectation {expected:.8g}, ratio {observed/expected:.4f}')
        assert abs(observed/expected-1) < .1
web = list(rows('web.tsv'))
for name, original in [('AR-1807A-raw',640),('AR-1629A-raw',341),('AR-1629B-raw',446),('NY-1629B-raw',555)]:
    part = [r for r in web if r['trial'] == name]
    assert len(part)==20
    assert sum(int(r['fixed_grid_inside']) for r in part) == original
    assert sum(int(r['exact_center_inside']) for r in part) == int(data[name,'112.5','upper','full']['center_inside'])
    print(name, 'peak', max(float(r['peak']) for r in part), 'rail hits', sum(int(r['rail_samples']) for r in part))
print(f'{len(data)} aggregate rows, {len(full)} full intervals and {len(web)} web segments verified')

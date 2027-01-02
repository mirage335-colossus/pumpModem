"""Conditional energy change using published held-out powers, no sample search."""
from pathlib import Path
import csv
import math
import sys

base = Path(__file__).resolve().parents[2]
with (base/'orbit/pass-times.tsv').open() as f:
    peak = float(next(r['peak_utc'] for r in csv.DictReader(f, delimiter='\t')
                      if r['site'] == 'CP'))
out = csv.writer(sys.stdout, delimiter='\t', lineterminator='\n')
out.writerow(['site', 'aperture_hz', 'period', 'windows', 'total_windows',
              'excess_fraction', 'change_if_recovered_0.335_db',
              'change_if_recovered_1_db', 'change_if_recovered_3_db'])
for site in ('FW', 'LV'):
    with (base/'strength/fine'/f'{site}-drift-series.csv').open() as f:
        rows = [r for r in csv.DictReader(f) if r['valid']=='1']
    assert len({r['tone_index'] for r in rows}) == 224
    for width, suffix in ((20,''),(48,'48')):
        # Same convention as strength/pooled.py. Keep negative individual excess.
        def excess(r):
            return (10**(float(r[f'signal_plus_noise{suffix}_dbfs'])/10) -
                    10**(float(r[f'noise_{width}hz_dbfs'])/10))
        total = math.fsum(map(excess, rows))
        assert total > 0
        for name, use in [('first_60s',lambda r: float(r['relative_s'])<60),
                          ('rising',lambda r: float(r['utc'])<peak),
                          ('peak_bin',lambda r: 143.36<=float(r['relative_s'])<153.60),
                          ('whole_word',lambda r: True)]:
            subset = [r for r in rows if use(r)]
            share = math.fsum(map(excess,subset))/total
            assert 0 <= share <= 1
            delta = [10*math.log10(1 + share*(10**(d/10)-1)) for d in (.335,1.,3.)]
            out.writerow([site,width,name,len(subset),len(rows),
                          *(f'{x:.5f}' for x in [share,*delta])])

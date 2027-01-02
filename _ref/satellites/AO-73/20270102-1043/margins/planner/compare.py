"""Compare within-site changes with the archived native forecast in matching time bins."""
import csv
import math
from pathlib import Path
from statistics import median
import sys


def table(path):
    with path.open() as stream:
        return list(csv.DictReader(stream, delimiter='\t'))


here = Path(__file__).resolve().parent
predictions = {(r['site'],round(float(r['mid_s']), 2)): float(r['combined_cn0_dbhz'])
               for r in table(here/'bins.tsv')}
assert len(predictions) == 56
matches = table(here.parent/'sites/rise-set-matches.tsv')
windows = table(here.parent/'sites/window-summary.tsv')
out = csv.writer(sys.stdout, delimiter='\t', lineterminator='\n')
out.writerow(['site','comparison','reference_mid_s','test_mid_s','measured_change_48_db',
              'measured_after_range_db','forecast_change_db','observed_minus_forecast_change_db'])
for site, name in [('FW','Fort Worth'),('LV','Loveland')]:
    data = [r for r in matches if r['site']==site]
    assert len(data)==11
    residuals = []
    for r in data:
        t0, t1 = float(r['rise_s']), float(r['set_s'])
        actual = float(r['snr48_set_minus_rise_db_if_resolved'])
        expected = predictions[site,t1] - predictions[site,t0]
        residuals.append(actual-expected)
        out.writerow([site,'set_minus_rise',t0,t1,actual,
                      r['snr48_range_corrected_proxy_delta_db_if_resolved'],
                      f'{expected:.4f}',f'{actual-expected:.4f}'])
    print(site, 'set advantage beyond forecast', sum(v>0 for v in residuals),
          'of',len(data), 'median dB',round(median(residuals),4),file=sys.stderr)
    near = next(r for r in windows if r['site']==name and r['period']=='near_symmetric')
    t = [float(x) for x in near['window_offsets_s'].split(',')]
    expected = predictions[site,148.48] - 10*math.log10(
        sum(10**(predictions[site,x]/10) for x in t)/len(t))
    actual = float(near['center_vs_period_48_db'])
    out.writerow([site,'center_minus_near',near['window_offsets_s'],148.48,actual,
                  f"{actual-float(near['range_only_center_vs_shoulder_db']):.4f}",
                  f'{expected:.4f}',f'{actual-expected:.4f}'])

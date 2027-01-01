"""Compare observed arcs at similar elevations. No gain or tree-loss inference."""
from collections import defaultdict
import csv
import datetime as dt
import math
import statistics

def stamp(t):
    return dt.datetime.fromtimestamp(t-21600,dt.timezone.utc).strftime('%H:%M:%S')

def db(v):
    return round(10*math.log10(v),3) if v>0 else ''

def mean(rows,k):
    return round(statistics.mean(float(g[int(float(row['utc']))][k]) for row in rows),2)

def measure(rows,prefix,bw,guard=0):
    valid=[r for r in rows if r[prefix+'valid']=='1' and abs(float(r['expected_audio_hz'])-7390)>=guard]
    if not valid:return [0,'','']
    def total(k):
        return math.fsum(10**(float(row[prefix+k])/10) for row in valid)
    ratio=total('signal_plus_noise_dbfs')/total('noise_'+str(bw)+'hz_dbfs')
    return [len(valid),db(ratio),db(ratio-1)]

g={int(r['epoch']):r for r in csv.DictReader(open('results/geometry.csv'))}
bands=defaultdict(list)
for r in csv.DictReader(open('snr/LV-final-series.csv')):
    t=float(r['utc'])
    if not 1798767108<=t<1798767600:continue
    elevation=float(g[int(t)]['CP_elevation_deg'])
    bands[int(elevation//5)*5,'rise' if t<1798767358 else 'set'].append(r)
header=['CP_elevation_lower_deg','CP_elevation_upper_exclusive_deg','arc','CST_first_window','CST_last_window',
        'CP_first_azimuth_deg','CP_last_azimuth_deg','CP_mean_elevation_deg','Auto_mean_W_model',
        'CP_mean_range_km','LV_mean_range_km','LV_mean_elevation_deg']
for label in ['20Hz','48Hz','20Hz_guard170','48Hz_guard235']:
    header.extend([label+'_'+k for k in ['windows','contrast_dB','snr_dB']])
with open('results/directions.csv','w') as f:
    w=csv.writer(f)
    w.writerow(header)
    for (lo,side),rr in sorted(bands.items()):
        first,last=(float(r['utc']) for r in [rr[0],rr[-1]])
        out=[lo,lo+5,side,stamp(first),stamp(last),g[int(first)]['CP_azimuth_deg'],g[int(last)]['CP_azimuth_deg']]
        out.extend(mean(rr,k) for k in ['CP_elevation_deg','Auto_PEP_W','CP_range_km','LV_range_km','LV_el_deg'])
        for args in [('frozen_',20),('frozen48_',48),('frozen_',20,170),('frozen48_',48,235)]:
            out.extend(measure(rr,*args))
        assert len(out)==len(header)
        w.writerow(out)

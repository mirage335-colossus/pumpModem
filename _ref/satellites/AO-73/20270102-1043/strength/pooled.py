# Aggregate native power estimates and recorded geometry only.
import csv,math,statistics,sys
from pathlib import Path

def db(x):
    return 10*math.log10(x) if x>0 else math.nan
def linear(x):
    return 10**(float(x)/10)
def stats(rows):
    if not rows: return [0,0]+[math.nan]*10
    def mean(field):
        return statistics.fmean(linear(r[field]) for r in rows)
    c=mean('signal_plus_noise_dbfs')
    n=mean('noise_20hz_dbfs')
    c48=mean('signal_plus_noise48_dbfs')
    n48=mean('noise_48hz_dbfs')
    def clipped(x):
        return math.log(min(25.,max(.05,x)))
    return [len(rows),len(set(r['tone_index'] for r in rows)),db(n),db((c-n)/n),db((c-n)/n)-db(2500/20),db((c48-n48)/n48),db((c48-n48)/n48)-db(2500/48),statistics.fmean(clipped(linear(r['signal_plus_noise_dbfs'])/linear(r['noise_20hz_dbfs'])) for r in rows),statistics.fmean(clipped(linear(r['wrong_tone_contrast_db'])) for r in rows if math.isfinite(float(r['wrong_tone_contrast_db']))),statistics.median(float(r['residual_hz']) for r in rows),statistics.median(abs(float(r['opposite_track_delta_hz'])) for r in rows),statistics.fmean(abs(float(r['opposite_track_delta_hz']))<=12 for r in rows)]
labels=['windows','visits','noise_20_dbfs','snr20_db','equiv2500_db','snr48_db','equiv2500_from48_db','mean_log','wrong_mean_log','median_residual_hz','median_delta_hz','within_12hz']
def emit(vals):
    print(*[f'{x:.5f}' if isinstance(x,float) else x for x in vals],sep='\t')
if __name__=='__main__':
    emit(['source','fold',*labels])
    for path in map(Path,sys.argv[1:]):
        with path.open() as f: data=[r for r in csv.DictReader(f) if r['valid']=='1']
        for fold in ['all','0','1']:
            emit([path.name.removesuffix('-drift-series.csv'),fold,*stats([r for r in data if fold=='all' or int(r['tone_index'])%2==int(fold)])])

#!/usr/bin/env python3
"""Run the native measurements and aggregate their numeric outputs."""
import csv, pathlib, subprocess, time, math, json
D=pathlib.Path(__file__).resolve().parent
root=D.parent
while time.time()<1798767615:
    time.sleep(min(1,1798767615-time.time()))
start='1798767108.096'
ref=str(root/'reference/actual.tsv')
log=open(D/'final-run.log','w',buffering=1)
def measure(source,orbit,prefix,*alignment):
    cmd=['/tmp/rs44-snr-measure',str(root/(source+'.adpcm')),str(root/(source+'.tsv')),str(root/orbit),ref,start,str(D/prefix),*map(str,alignment)]
    print(' '.join(cmd),file=log,flush=True)
    subprocess.run(cmd,stdout=log,stderr=log,check=True)
def aggregate(prefix,output,mode):
    subprocess.run(['python3',str(D/'aggregate.py'),str(D/(prefix+'-series.csv')),str(D/output),'1',mode],stdout=log,stderr=log,check=True)
for site,source,orbit,dt,hz,lo,hi in [('LV','LV-RS44-1','LV.orbit',-.125,-320,-400,-240),('NY','NYB-RS44-1','NY.orbit',.125,1512,1420,1600)]:
    measure(source,orbit,site+'-final',dt,hz,.17,-.5,.5,-3000,3000)
    aggregate(site+'-final',site+'-final-buckets.csv','frozen')
    aggregate(site+'-final',site+'-final-48hz-buckets.csv','frozen48')
    measure(source,orbit,site+'-tracked','fit',.17,-.5,.5,lo,hi)
    aggregate(site+'-tracked',site+'-tracked-buckets.csv','adaptive')
    print(site,'complete',time.time(),file=log,flush=True)
# Unconfirmed sites keep empty qualified tables and separate diagnostic evidence.
header=next(csv.reader(open(D/'LV-final-buckets.csv')))
for site in ['WV','NM']:
    for suffix in ['-final-buckets.csv','-final-48hz-buckets.csv']:
        with open(D/(site+suffix),'w',newline='') as f:
            csv.writer(f).writerow(header)
future=[]
for audio in sorted(root.glob('NM2-RS44[CD]-*.adpcm')):
    part=int(audio.stem.rsplit('-',1)[1]);group=audio.stem.split('RS44')[1].split('-')[0];prefix=f'NM-{group}{part}-candidate'
    if audio.stat().st_size<1009:
        print('skip incomplete source',audio.name,file=log,flush=True);continue
    try:
        measure(audio.stem,'NM.orbit',prefix,.0625,2290,.17,-1.5,1.5,-9000,9000)
    except subprocess.CalledProcessError:
        print('segment measurement failed',audio.name,file=log,flush=True);continue
    if group=='C' and part<4:continue
    rows=[r for r in csv.DictReader(open(D/(prefix+'-series.csv'))) if r['frozen_valid']=='1' and 1798767495<=float(r['utc'])<1798767599.616 and r['frozen_wrong_tone_contrast_db']!='']
    if not rows:continue
    c=sum(10**(float(r['frozen_signal_plus_noise_dbfs'])/10) for r in rows)
    b=sum(10**(float(r['frozen_noise_20hz_dbfs'])/10) for r in rows)
    expected=sum(math.log(min(25,max(.05,10**(float(r['frozen_contrast_db'])/10)))) for r in rows)/len(rows)
    wrong=sum(math.log(min(25,max(.05,10**(float(r['frozen_wrong_tone_contrast_db'])/10)))) for r in rows)/len(rows)
    future.append(dict(segment=audio.stem,windows=len(rows),first_utc=min(float(r['utc']) for r in rows),last_utc=max(float(r['utc']) for r in rows),expected_mean_log_ratio=expected,wrong_mean_log_ratio=wrong,contrast_db=10*math.log10(c/b),status='exploratory; original failures retained'))
with open(D/'NM-future-results.csv','w',newline='') as f:
    keys=['segment','windows','first_utc','last_utc','expected_mean_log_ratio','wrong_mean_log_ratio','contrast_db','status']
    w=csv.DictWriter(f,fieldnames=keys);w.writeheader();w.writerows(future)
summary=[]
for site in ['LV','NY']:
    for mode,suffix in [('fixed20','-final-buckets.csv'),('fixed48','-final-48hz-buckets.csv'),('tracked20','-tracked-buckets.csv')]:
        rows=list(csv.DictReader(open(D/(site+suffix))))
        c=sum(float(r['signal_plus_noise'])*int(r['valid_windows']) for r in rows)
        b=sum(float(r['noise_reference'])*int(r['valid_windows']) for r in rows)
        bw=float(rows[0]['noise_bandwidth_hz'])
        summary.append(dict(site=site,mode=mode,seconds=len(rows),first_utc=rows[0]['utc'],last_utc=rows[-1]['utc'],contrast_db=10*math.log10(c/b),snr_2500hz_db=10*math.log10(c/b-1)-10*math.log10(2500/bw) if c>b else '',status='identified expected pattern; GUI result separate'))
with open(D/'final-summary.csv','w',newline='') as f:
    w=csv.DictWriter(f,fieldnames=list(summary[0]));w.writeheader();w.writerows(summary)
print('completed',time.time(),file=log,flush=True)
print(json.dumps({'summary':summary,'NM_future':future},indent=2),flush=True)

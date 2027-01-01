"""Work on per-window estimates exported by the native analysis. No audio."""
import math, csv, datetime, statistics, sys
from collections import defaultdict
g={int(r['epoch']):r for r in csv.DictReader(open('results/geometry.csv'))}
D=1798767108.096; P=1798767358.
key=sys.argv[1] if len(sys.argv)>1 else 'final'
def db(x):return round(10*math.log10(x),3) if x>0 else ''
def utc(t):return datetime.datetime.fromtimestamp(t,datetime.timezone.utc).strftime('%H:%M:%S')
def stats(rr):
 c=sum(v[1] for v in rr); b=sum(v[2] for v in rr); w=[v[3] for v in rr if v[3]!=None]
 return [utc(rr[0][0]),utc(rr[-1][0]),len(rr),db(c/b),db((c-b)/b),db(c/len(rr)),db(b/len(rr)),db(sum(w)/len(w)) if w else '']
head=['site','measurement_Hz','section','LV_fixed_line_guard','first_UTC','last_UTC','windows','contrast_dB','snr_dB','target_band_dBFS','noise_band_dBFS','control_mean_ratio_dB']
tab=csv.writer(open(('results' if key=='final' else '/tmp')+'/sections.csv','w'));tab.writerow(head)
for site in ('LV','NY'):
 r=list(csv.DictReader(open('snr/'+site+'-'+key+'-series.csv')))
 for bw,pref,guard in [(20,'frozen_',170),(48,'frozen48_',235)]:
  for skip in ([False,True] if site=='LV' else [False]):
   acc=defaultdict(list)
   for row in r:
    t=float(row['utc']); i=int(t)
    if row[pref+'valid']!='1':continue
    if skip and abs(float(row['expected_audio_hz'])-7390)<guard:continue
    el=float(g[i]['CP_elevation_deg']); side='Rising' if t<P else 'Setting'
    c=10**(float(row[pref+'signal_plus_noise_dbfs'])/10); b=10**(float(row[pref+'noise_'+str(bw)+'hz_dbfs'])/10)
    w=row['frozen_wrong_tone_contrast_db']
    val=t,c,b,(10**(float(w)/10) if bw==20 and w else None)
    acc['All DATA'].append(val)
    if t>=P-30 and t<P+30:acc['Peak ±30 s'].append(val)
    if el>=70:acc['70° and higher'].append(val)
    if el>=40 and el<50:acc[side+' 40–50°'].append(val)
    if el>=50 and el<60:acc[side+' 50–60°'].append(val)
    if row['measurement_phase']=='untouched_late': acc['Late validation'].append(val)
    t0=30*int(float(row['relative_s'])//30)
    acc[f'{t0:03d}–{min(t0+30,491.52)} s'].append(val)
   for section,rr in acc.items():
    tab.writerow([site,bw,section,guard if skip else 0]+stats(rr))

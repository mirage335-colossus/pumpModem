"""Summarize the native analyzer's per-window estimates by production tone."""
import math, csv, sys, datetime as dt
from collections import defaultdict
D=1798767108.096
key=sys.argv[1] if len(sys.argv)>1 else 'final'
def iso(t):
 return dt.datetime.fromtimestamp(t,dt.timezone.utc).isoformat(timespec='milliseconds').replace('+00:00','Z')
def db(x):return round(10*math.log10(x),4) if x>0 else ''
g={int(r['epoch']):r for r in csv.DictReader(open('results/geometry.csv'))}
ref=list(csv.DictReader([l for l in open('reference/actual.tsv') if not l.startswith('#')],delimiter='\t'))
assert len(ref)==192
a=defaultdict(list)
for s in ('LV','NY'):
 for r in csv.DictReader(open('snr/'+s+'-'+key+'-series.csv')):
  if r['frozen_valid']=='1':a[s,int(r['tone_index'])].append(r)
cols=['start_UTC','time_s','index_0based','offset_Hz','normalized_envelope','CP_el_deg','CP_bearing_deg','modeled_Auto_PEP_W']
cols+=[s+'_'+c for s in ['LV','NY'] for c in ['valid_windows','mean_expected_USB_Hz','mean_expected_RF_Hz','contrast20_dB','snr20_dB','snr48_dB','target20_dBFS','noise20_dBFS','near_7390Hz_20Hz_guard','near_7390Hz_48Hz_guard']]
with open(('results' if key=='final' else '/tmp')+'/tones.csv','w') as f:
 w=csv.writer(f);w.writerow(cols)
 for i,tone in enumerate(ref):
  t=D+float(tone['start_s']);geo=g[round(t+1.28)]
  data=[iso(t),tone['start_s'],i,tone['rf_offset_hz'],tone['amplitude'],geo['CP_elevation_deg'],geo['CP_azimuth_deg'],geo['Auto_PEP_W']]
  for s in ('LV','NY'):
   rows=a[s,i]
   if not rows:data.extend([0]+['']*9); continue
   n=len(rows); hz=sum(float(r['expected_audio_hz']) for r in rows)/n
   def avg(k):return sum(10**(float(r[k])/10) for r in rows)/n
   c=avg('frozen_signal_plus_noise_dbfs'); b=avg('frozen_noise_20hz_dbfs')
   c48=avg('frozen48_signal_plus_noise_dbfs');b48=avg('frozen48_noise_48hz_dbfs')
   data+=[n,round(hz,2),round(435622000+hz,2),db(c/b),db(c/b-1),db(c48/b48-1),db(c),db(b)]
   data += [int(any(abs(float(r['expected_audio_hz'])-7390)<guard for r in rows)) if s=='LV' else '' for guard in (170,235)]
  assert len(data)==len(cols)
  w.writerow(data)

"""Read a recorded GUI timeline. Mark invalid coverage instead of inferring quiet."""
import csv
from pathlib import Path
import sys
import datetime as dt

def stamp(t):
    return dt.datetime.fromtimestamp(t,dt.timezone.utc).isoformat(timespec='milliseconds').replace('+00:00','Z')

folder=Path(sys.argv[1])
rows=[r for r in csv.DictReader(open(folder/'capture.tsv'),delimiter='\t') if r['applied_audio_center_hz']]
start=1798767108.096
end=start+491.52
audio=[r for r in rows if int(r['samples']) and r['utc']!='-']
def span(r):
    a=float(r['utc'])
    return a,a+int(r['samples'])*float(r['seconds_per_frame'])
def window(r):
    a,b=span(r)
    return a<end and b>start
epoch=[r for r in audio if window(r)]
print('GUI pass recording',folder.name,'timeline through',stamp(span(audio[-1])[1]))
print('Total rows',len(rows),'indexed frames',sum(int(r['samples']) for r in rows),'file frames',(folder/'capture.f32le').stat().st_size//4)
markers=[r for r in rows if any(int(r[k]) for k in ('clock_discontinuity','discontinuity','ended'))]
print('Stream boundary rows',len(markers))
for r in markers[:15]:
    a=[x for x in audio if int(x['seq'])<int(r['seq'])]
    b=[x for x in audio if int(x['seq'])>int(r['seq'])]
    print('sequence',r['seq'],'previous end',stamp(span(a[-1])[1]) if a else '-',
          'next start',stamp(span(b[0])[0]) if b else '-','ended',r['ended'])
if not epoch:sys.exit('No recorded DATA interval')
print('DATA rows',len(epoch),'bracket',stamp(span(epoch[0])[0]),stamp(span(epoch[-1])[1]))
for k in ['tuning_generation','satellite_if','utc_source','clock_discontinuity','timing_revision']:
    print(k,sorted(set(r[k] for r in epoch)))
for k in ['first_frame','sample_offset']:
    print(k,'breaks',sum(int(a[k])+int(a['samples'])!=int(b[k]) for a,b in zip(epoch,epoch[1:])))
    assert all(int(a[k])+int(a['samples'])==int(b[k]) for a,b in zip(epoch,epoch[1:]))
drift=[abs(span(a)[1]-span(b)[0])*1000 for a,b in zip(epoch,epoch[1:])]
print('Largest adjacent timestamp discrepancy during DATA, ms',round(max(drift,default=0),5))
for r in epoch:
    if int(r['timing_revision']):print('Ingress time revision',stamp(float(r['utc'])),float(r['ingress_adjustment_seconds'])*1000,'ms')
assert not any(int(epoch[0]['seq'])<=int(r['seq'])<=int(epoch[-1]['seq']) for r in markers)
assert len(set(r['tuning_generation'] for r in epoch))==1
if span(epoch[0])[0]>start or span(epoch[-1])[1]<end:sys.exit('Incomplete window. Recording must extend across both DATA boundaries.')
print('Whole DATA interval bracketed in one GUI recording sequence.')

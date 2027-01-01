"""Verify byte-level GUI input against write records, with no modem code."""
from pathlib import Path
import sys, re, csv, hashlib
folder=Path(sys.argv[1] if len(sys.argv)>1 else 'locked')
log=(folder/'pace.log').read_text()
start=float(re.search(r'^start (\d+\.\d+)',log,re.M)[1])
sent=(folder/'sent.s16').read_bytes()
echo=(folder/'echo.raw').read_bytes()
assert len(echo)>65536
off=sent.find(echo[:65536])
assert off>=0 and off%4800==0
common=min(len(echo),len(sent)-off)
assert sent[off:off+common]==echo[:common]
rows=[line.split() for line in (folder/'mix.tsv').read_text().splitlines() if len(line.split())==4]
i=off//4800
t0=start+int(rows[i][0])/48000
print('GUI ALSA file-plugin capture compared with the bytes supplied by the native bridge')
print('matched bytes',common,'feed offset',off,'session recording-derived start',round(t0,3),'through',round(t0+common/96000,3))
print('SHA256',hashlib.sha256(echo[:common]).hexdigest())
A=1798767108.096;B=A+491.52
pairs=[]
for j,row in enumerate(rows[i:]):
 t=start+int(row[0])/48000
 if A-.10<t<B+.10:pairs.append((j,t,int(row[1]),float(row[3])))
if not pairs:raise SystemExit('Pre-DATA')
print('DATA window sampled by',len(pairs),'50ms blocks, first',pairs[0][1],'last',pairs[-1][1])
print('maximum absolute pacing error, ms',round(max(abs(r[1]+.05-r[3]) for r in pairs)*1000,4))
print('dial range',min(r[2] for r in pairs),max(r[2] for r in pairs),'maximum step',max(abs(b[2]-a[2]) for a,b in zip(pairs,pairs[1:])))
assert all(abs(t-t0-.05*j)<.00001 for j,t,_,_ in pairs)
assert all(435620000<dial<435650000 for _,_,dial,_ in pairs)
assert all(abs(b[2]-a[2])<40 for a,b in zip(pairs,pairs[1:]))
assert t0<A and t0+common/96000>B and pairs[-1][1]>=B
print('Full DATA audio input and tracked tuning verified. GUI message result is separate.')

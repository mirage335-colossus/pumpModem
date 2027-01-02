"""Verify all regenerated fixtures, identities, withdrawals and receipt sequences."""
import csv
import hashlib
from pathlib import Path
import sys

harness=Path(__file__).resolve().parent
fixtures,results=map(Path,sys.argv[1:])
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()
def rows(path):
    with path.open() as f: return list(csv.DictReader(f,delimiter='\t'))
def fields(line):
    return dict(part.split('=',1) for part in line.split() if '=' in part)
def check(ok,label):
    if not ok: raise ValueError(label)

table=rows(results/'trials.tsv')
expected=rows(harness/'cases.tsv')
check([t['trial'] for t in table]==[e['label'] for e in expected],'missing or reordered rows')
manifest=digest(fixtures/'AR-1807A-0/session.txt')
for t in table:
    x=t['trial']
    source=fixtures/t['fixture']
    check(t['session_sha256']==manifest,x+' public manifest')
    for key,name in (('session','session.txt'),('map','capture.tsv'),('pcm','capture.f32le')):
        check(t[key+'_sha256']==digest(source/name),x+' '+name)
    if x.startswith('AR24-'):
        check(t['map_sha256']==digest(fixtures/'AR-1807A-0/capture.tsv'),x+' matched map')
    lines=(results/(x+'.log')).read_text().splitlines()
    check(len([l for l in lines if l.startswith('profile=')])==4 and t['calendars']=='4',x+' calendars')
    check(t['gaps']=='0' and t['workers']=='2' and t['route']=='CPU',x+' receiver')
    receipts=[fields(l) for l in lines if l.startswith('receipt=')]
    if t['DATA']=='1':
        check([r['receipt'] for r in receipts]==list('011113'),x+' decisions')
        check([int(r['ordinal']) for r in receipts]==[int(t['ordinal'])+i*10 for i in range(6)],x+' UTC sequence')
        check(receipts[0]['payload']==t['payload'] and float(receipts[0]['score'])>=float(receipts[0]['cutoff']),x+' DATA')
        check(t['intact']==t['ab3pi']==t['gui_complete']=='1',x+' intact text')
        check(t['pass_end']==t['no_room']==t['interrupted_data']=='0',x+' no substitutions')
    else:
        check(t['DATA']==t['complete']==t['gui_complete']=='0',x+' no recovered words or closure')
    expected_exit=int((t['expectation']=='word')!=(t['DATA']=='1'))
    check(int(t['exit'])==expected_exit,x+' exit')
    print(x,'hashes=3 calendars=4 DATA='+t['DATA'],'gui_complete='+t['gui_complete'],'exit='+t['exit'])

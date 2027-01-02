"""Audit the observed audio counters and wall-clock mapping, independently of RF."""
import csv, statistics, pathlib
rows=list(csv.DictReader((pathlib.Path(__file__).parent/'alsa.tsv').open(),delimiter='\t'))
active=[r for r in rows if r['state']=='RUNNING']
states=[(r['unix_s'], r['state']) for k,r in enumerate(rows) if k==0 or r['state']!=rows[k-1]['state']]
print('Transitions UTC Unix seconds',states)
assert [s for t,s in states]==['closed','SETUP','PREPARED','RUNNING','DRAINING','closed']
assert len({r['owner_pid'] for r in active})==1
assert all(int(b['hw_ptr'])>int(a['hw_ptr']) for a,b in zip(active,active[1:]))
print('Increasing hw_ptr observations',len(active),'audio thread',active[0]['owner_pid'])
offsets=[float(r['unix_s'])-float(r['mono_s']) for r in rows]
print('Wall minus monotonic range, ms',round((max(offsets)-min(offsets))*1000,4))
triggers={float(r['trigger_time']) for r in active}
assert len(triggers)==1
start=triggers.pop()+statistics.median(offsets)
opening=round(start/2.048)
print('ALSA trigger mapped to UTC',round(start,6),'nearest 2.048 s opening',opening,'at',round(2.048*opening,6))
inferred=[float(r['unix_s'])-int(r['hw_ptr'])/48000 for r in active]
print('UTC minus hw_ptr/48000 min, median, max',*(round(t,6) for t in [min(inferred),statistics.median(inferred),max(inferred)]))
last=next(r for r in rows if r['state']=='DRAINING')
assert int(last['appl_ptr'])==48000*224*128//100
print('Submitted frames at drain',last['appl_ptr'],'duration at 48 kHz',int(last['appl_ptr'])/48000,'s')
print('Final observed hw_ptr',last['hw_ptr'],'delay',last['delay'])
mix=[r['pcm_left'] for r in active if r['pcm_left']]
print('Running left-channel mixer reads',len(mix),sorted(set(mix)))
print('First and last sampled PCM levels',rows[0]['pcm_left'],next(r['pcm_left'] for r in reversed(rows) if r['pcm_left']))

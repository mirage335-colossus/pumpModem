# Join reports only. All acquisition, selection, decoding and verification are C++.
from pathlib import Path
import csv, json
from collections import Counter
def read(p):
    with Path(p).open() as f:
        return list(csv.DictReader(f,delimiter='\t'))
def write(name,rows):
    with Path(name).open('w') as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0]),delimiter='\t',lineterminator='\n')
        w.writeheader()
        w.writerows(rows)
strong=read('scheduled-slots.tsv')
candidates=read('scheduled-candidates.tsv')
reviews={(r['slot'],r['path']):r for r in read('review.tsv') if r['time']=='scheduled'}
assert len(reviews)==len(candidates)==669 and len(strong)==96
playback={x['slot'] for x in read('../station/slots.tsv')}
assert set(range(1,97))-{int(k) for k in playback}=={95}
observations=[]
for r in candidates:
    if r['classification']!='strong': continue
    m=reviews[(r['slot'],r['source'])]
    assert m['level']==r['classification'] and r['selected']==m['chosen_by_merge']
    observations.append(dict(r,matched_verified_page=m['match_after_verification']))
for s in strong:
    s['local_USB_playback']='yes' if s['slot'] in playback else 'missed'
    s['winner_matches_verified_page']=reviews[(s['slot'],s['winner_source'])]['match_after_verification'] if s['winner_source'] else ''
    s['local_archive']='saved' if int(s['slot'])<=93 else 'unavailable'
assert Counter(s['winner_matches_verified_page'] for s in strong)=={'1':53,'0':26,'':17}
assert len(observations)==120
write('strong-positions.tsv',strong)
write('strong-observations.tsv',observations)
print("Verified 120 strong observations at 79 positions, 53 correct and 26 incorrect winners.")

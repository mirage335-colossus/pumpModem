"""Cross-check the retained reports using their public sample and score columns."""
from pathlib import Path
from xml.etree import ElementTree
import csv, sys
out=Path(sys.argv[1])
sites=[line.split()[0] for line in Path(__file__).with_name('sites.tsv').read_text().splitlines() if line]
ElementTree.parse(out/'contrast.svg')
def read(name):
    with (out/name).open() as f:return list(csv.DictReader(f,delimiter='\t'))
def parse(line):
    return dict(field.split('=',1) for field in line.split() if '=' in field)
for site in sites:
    for tag in [site,site+'-before',site+'-after']:
        lines=(out/(tag+'-fit.txt')).read_text().splitlines()
        info={}
        for line in lines:info.update(parse(line))
        acceptance=int(info['accepted'])
        ranks=[int(parse(line)['rank1004']) for line in lines if line.startswith('ranking=')]
        words=read(tag+'-rank.tsv')
        assert len(words)==1024
        for i,key in enumerate(('full_score','first480_score','last160_frozen_score')):
            answer=float(words[1004][key])
            higher=sum(float(r[key])>answer for r in words)
            ties=sum(float(r[key])==answer for r in words)
            assert higher+1<=ranks[i]<=higher+ties
        for kind in ('series','historical'):
            rows=[r for r in read(tag+'-'+kind+'.tsv') if r['width_hz']=='112.5']
            assert rows and len({int(r['index']) for r in rows})==len(rows)
            for row in rows:
                frame=int(row['raw_frame'])
                assert frame%192==0
                assert abs(float(row['utc'])-float(info['first_sample'])-(frame+672)/48000)<1.1e-5
                if kind=='series':
                    assert int(row['accepted'])==acceptance
                    assert (row['late']=='1')==(float(row['utc'])>float(info['late_boundary']))
            if kind=='historical':
                training_end=max(int(r['raw_frame'])+1344 for r in rows if int(r['index'])<480)
                holdout_start=min(int(r['raw_frame']) for r in rows if int(r['index'])>=480)
                assert training_end<=holdout_start
        print(tag,'accepted',acceptance,'ranks',*ranks)

"""Reproduce 1760-tone 3-site maxima and ±205 s controls."""
from pathlib import Path
import csv
import sys, gzip
ROOT=Path(sys.argv[1])
SITES=('FW-wide','NM-wide','NTX-wide')
KINDS=('actual','precontrol','postcontrol')
def load(kind,site,sense,model):
 p=ROOT/kind/site/f'{model}-{sense}.tsv'
 with (p.open(newline='') if p.exists() else gzip.open(str(p)+'.gz','rt',newline='')) as f:
  return {float(row['offset_hz']):(float(row['best_stat']),float(row['lag_s'])) for row in csv.DictReader(f,delimiter='\t') if row['tone_count']=='1760'}
def score(rows,x):
 picks=[max((m[o][0],o,m[o][1]) for o in (x+k*15.625 for k in range(-3,4))) for m in rows]
 return picks
for model in ('nominal','corrected'):
 for sense in ('inverting','other'):
  sets={kind:[load(kind,site,sense,model)for site in SITES]for kind in KINDS}
  xs=sorted(sets['actual'][0])
  if len(xs)!=1313 or any(sorted(row)!=xs for group in sets.values() for row in group):
   raise ValueError(f'incomplete {model}/{sense} frequency grid')
  windows=xs[3:-3]
  def mean(kind,x):return sum(s[0] for s in score(sets[kind],x))/3
  selected=max(windows,key=lambda x:mean('actual',x))
  peak=score(sets['actual'],selected)
  print(model,sense,'selected_Hz',round(selected,3),'site_score_offset_lag',[(round(s,4),round(o,3),round(l,3))for s,o,l in peak],'mean',round(mean('actual',selected),4),'lag_span',round(max(v[2]for v in peak)-min(v[2]for v in peak),3))
  for kind in KINDS:
   print(kind,'neighbors_at_least_selected',sum(mean(kind,x)>=mean('actual',selected) for x in windows),'/1307','max_mean',round(max(mean(kind,x)for x in windows),4))

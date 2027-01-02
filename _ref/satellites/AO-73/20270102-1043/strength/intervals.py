"""Summarize later scored windows separately from the initial look at the recordings."""
from pathlib import Path
from pooled import csv,labels,stats,emit
import sys
out=Path(sys.argv[1])
emit(['source','visit_range',*labels])
for path in sorted(out.glob('[A-Z]*-drift-series.csv')):
    with path.open() as src:data=[r for r in csv.DictReader(src) if r['valid']=='1']
    for phase,a,b in [('first_70',0,70),('later_154',70,224),('last_96',128,224)]:
        rows=[r for r in data if a<=int(r['tone_index'])<b]
        emit([path.name.removesuffix('-drift-series.csv'),phase,*stats(rows)])

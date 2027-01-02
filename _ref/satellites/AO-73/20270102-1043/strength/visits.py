# Join native cross-validated power rows to timing metadata and station geometry.
# Only tabulation and power statistics. No sample processing or frequency search.
import csv,math,sys,collections
from pathlib import Path
from datetime import datetime,timezone
from pooled import labels,stats

out=Path(sys.argv[1])
stations=Path(sys.argv[2])
with (out/'observed-tones.tsv').open() as f:
    opening=float(next(f).split('snapped_data_start_unix_s=')[-1])
    ref=list(csv.DictReader((s for s in f if not s.startswith('#')),delimiter='\t'))

def geometry(site):
    with (stations/(site+'39444.orbit.tsv')).open() as f:
        return {int(r['unix_utc']):float(r['el_deg']) for r in csv.DictReader(f,delimiter='\t')}
def elevation(table,t):
    i=math.floor(t)
    return table[i]+(t-i)*(table[i+1]-table[i])

tx=geometry('CP')
with (out/'visits.csv').open('w') as visits,(out/'bins.csv').open('w') as bins,(out/'coverage.tsv').open('w') as coverage:
    per=csv.writer(visits,lineterminator='\n')
    grouped=csv.writer(bins,lineterminator='\n')
    counts=csv.writer(coverage,delimiter='\t',lineterminator='\n')
    common=['site','mid_utc','mid_s','tx_el_deg','rx_el_deg']
    per.writerow([*common,'visit','symbol','copy','position','rf_offset_hz',*labels])
    grouped.writerow([*common,'first_visit','last_visit',*labels])
    counts.writerow(['site','valid_visits','unmeasured_visits','nonpositive_48Hz_excess','positive_48Hz_excess','over_0dB_48Hz_excess','visits_rx_above_horizon','distinct_symbols_measured','symbols_positive_excess','strongest_visit_excess_48_dB'])
    for input_line in (Path(__file__).with_name('sites.txt')).read_text().splitlines():
        tag,site,audio,lag,*end=input_line.split()
        path=out/(tag+'-drift-series.csv')
        if not path.exists(): continue
        rx=geometry(site)
        obs=collections.defaultdict(list)
        with path.open() as f:
            for row in csv.DictReader(f):
                k=int(row['tone_index'])
                assert int(row['fit_training_parity'])!=k%2
                if row['valid']=='1': obs[k].append(row)
        def metadata(a,b):
            t=(float(ref[a]['start_s'])+float(ref[b]['end_s']))*.5
            z=datetime.fromtimestamp(opening+t,timezone.utc).isoformat(timespec='milliseconds').replace('+00:00','Z')
            return [tag,z,round(t,3),round(elevation(tx,opening+t),3),round(elevation(rx,opening+t),3)]
        def compact(vals):
            return [round(v,5) if math.isfinite(v) else '' for v in vals]
        symbols=set()
        positive=set()
        snrs=[]
        visible=0
        for k,r in enumerate(ref):
            row=metadata(k,k)
            visible+=row[4]>=0
            power=stats(obs[k])
            if power[0]:
                symbols.add(r['symbol'])
                if math.isfinite(power[5]):
                    positive.add(r['symbol'])
                    snrs.append(power[5])
            per.writerow([*row,k,r['symbol'],r['copy'],r['position'],r['rf_offset_hz'],*compact(power)])
        for a in range(0,len(ref),8):
            b=min(a+7,len(ref)-1)
            grouped.writerow([*metadata(a,b),a,b,*compact(stats([row for i in range(a,b+1) for row in obs[i]]))])
        valid=sum(bool(v) for v in obs.values())
        counts.writerow([tag,valid,len(ref)-valid,valid-len(snrs),len(snrs),sum(v>0 for v in snrs),visible,len(symbols),len(positive),round(max(snrs),3) if snrs else ''])

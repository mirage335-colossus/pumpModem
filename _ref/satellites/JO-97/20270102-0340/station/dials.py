"""Tabulate the GUI RF shift readouts against the independent 1 Hz prediction."""
from pathlib import Path
import csv, datetime
here=Path(__file__).parent
with (here.parent/'geometry'/'fresh.csv').open() as f:
    rates={int(r['utc']):float(r['range_rate_km_s']) for r in csv.DictReader(f) if r['site']=='CP'}
print('screenshot','unix_s','display_Hz','predicted_uplink_Hz','dial_minus_prediction_Hz',sep='\t')
for line in (here/'dials.source').read_text().splitlines():
    stamp,shift=line.split()
    utc=int(datetime.datetime.strptime('20270102'+stamp,'%Y%m%d%H%M%S').replace(tzinfo=datetime.timezone.utc).timestamp())
    predicted=435104000/(1-rates[utc]/299792.458)
    print(stamp+'.png',utc,shift,f'{predicted:.2f}',f'{int(shift)-predicted:.2f}',sep='\t')

"""Compare the SO-131 RF shift field to the independent Cedar Park trajectory."""
from pathlib import Path
import csv
import datetime

here = Path(__file__).parent
with (here.parent / 'geometry' / 'fresh.csv').open() as source:
    rates = {int(row['utc']): float(row['range_rate_km_s'])
             for row in csv.DictReader(source) if row['site'] == 'CP'}

# Labels record the observed reference in each interval. The image times are
# coarse and do not establish when any individual radio command took effect.
print('HHMMSS_UTC', 'unix_s', 'display_Hz', 'reference', 'predicted_Hz',
      'display_minus_prediction_Hz', sep='\t')
for line in (here / 'dials.source').read_text().splitlines():
    stamp, value = line.split()
    when = datetime.datetime.strptime('20270102' + stamp, '%Y%m%d%H%M%S')
    utc = int(when.replace(tzinfo=datetime.timezone.utc).timestamp())
    q = 1 - rates[utc] / 299792.458
    if '040857' <= stamp <= '040928':
        label, predicted = 'TX_stepped_USB', 145925000 / q - 1531
    elif '040842' <= stamp <= '040855':
        label, predicted = 'RX_USB', 436888000 * q - 1650
    else:
        label, predicted = 'RX_IF', 436888000 * q
    print(stamp, utc, value, label, f'{predicted:.2f}',
          f'{int(value) - predicted:.2f}', sep='\t')

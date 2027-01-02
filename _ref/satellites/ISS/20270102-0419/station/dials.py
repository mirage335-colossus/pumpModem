"""Audit the observed ISS GUI references against the uncorrected Cedar Park GP."""
import csv
import datetime
from pathlib import Path

here = Path(__file__).parent
with (here.parent / 'geometry' / 'fresh.csv').open() as source:
    rates = {int(row['utc']): float(row['range_rate_km_s'])
             for row in csv.DictReader(source) if row['site'] == 'CP'}

print('HHMMSS_UTC', 'unix_s', 'display_Hz', 'reference', 'predicted_Hz',
      'display_minus_prediction_Hz', sep='\t')
observed = (here / 'dials.source').read_text().splitlines()
times = (here / 'observation.log').read_text().splitlines()
for logged, line in zip(times, observed, strict=True):
    stamp, value, reference = line.split()
    assert stamp == logged
    when = datetime.datetime.strptime('20270102' + stamp, '%Y%m%d%H%M%S')
    utc = int(when.replace(tzinfo=datetime.timezone.utc).timestamp())
    q = 1 - rates[utc] / 299792.458
    # The FM-D uplink tracks the carrier. The narrow receive dial and
    # the wide IF center refer to different points on the upper sideband.
    if reference == 'TX_FMD':
        hz = 145990000 / q
    elif reference == 'RX_USB':
        hz = 437800000 * q - 750
    elif reference == 'RX_IF':
        hz = 437800000 * q + 900
    elif reference in ('map', 'survey'):
        # No main-channel dial comparison on the map or in passive survey.
        assert (value == '-') == (reference == 'map')
        print(stamp, utc, value, reference, '-', '-', sep='\t')
        continue
    else:
        raise ValueError(reference)
    print(stamp, utc, value, reference, f'{hz:.2f}',
          f'{int(value) - hz:.2f}', sep='\t')

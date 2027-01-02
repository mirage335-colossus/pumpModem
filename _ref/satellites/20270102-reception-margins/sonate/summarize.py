"""Summarize the native window measurements and unmodified GUI replay handler."""
import csv
import hashlib
import math
from pathlib import Path
import re
from statistics import median
import sys


def table(path):
    with path.open() as f:
        return list(csv.DictReader(f, delimiter='\t'))


def save(name, rows):
    with (dest / name).open('w') as f:
        out = csv.DictWriter(f, fieldnames=list(rows[0]), delimiter='\t', lineterminator='\n')
        out.writeheader()
        out.writerows(rows)


def digest(p):
    with p.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def db(x):
    return 10 * math.log10(x) if x > 0 else None


def fmt(x):
    return '-' if x is None else f'{x:.3f}'


def distribution(name, ratios):
    a = sorted(ratios)
    return {f'{name}_p{p}_dB': fmt(db(a[round((len(a)-1)*p/100)])) for p in (10,50,90)}


work, dest = map(Path, sys.argv[1:3])
levels = ['clean', *sys.argv[3:], 'noise']
archive = Path(__file__).resolve().parents[2] / 'SONATE-2/20270101-2343'
timeline = table(archive / 'field-timeline.tsv')
base = archive / 'station/pass-1798847014828474-0'
record = table(work / 'clean.tsv')
slots = range(96)
assert len(record) == len(timeline) == 96
assert digest(base / 'capture.tsv') == 'bb443f4b4b6ec6aba8d2cf11f1f3b7135f4d494f229055fad3d7c8afb10176e9'
assert digest(base / 'capture.f32le') == '1f3ccbe3cd64d371ff4e37492aff7227c1dfd1da0a6396cf88242fb3d6f3e8b3'
for i in slots:
    assert record[i]['slot'] == timeline[i]['slot'] == str(i+1)
    assert record[i]['key_utc_s'] == timeline[i]['key_epoch_utc']
quiet = [i for i in slots if timeline[i]['scheduled'] == 'quiet' and i+1 != 42]
gateway = [i for i in slots if timeline[i]['gateway_packet_ids'] != '-']
played = [i for i in slots if timeline[i]['played_record'] == 'yes']
assert (len(quiet),len(gateway),len(played)) == (31,23,64)
assert set(gateway) <= set(played)
powers, results = {}, []
for level in levels:
    pair = work if level == 'clean' else work / level
    assert digest(pair / 'capture.tsv') == digest(base / 'capture.tsv')
    if level == 'clean':
        assert digest(pair / 'capture.f32le') == digest(base / 'capture.f32le')
    rows = table(work / f'{level}.tsv')
    assert len(rows) == 96
    assert all([r[k] for k in ('offset','slot','key_utc_s')] ==
               [record[i][k] for k in ('offset','slot','key_utc_s')] for i, r in enumerate(rows))
    powers[level] = [float(r['band_6_18']) for r in rows]
    log = (work / f'{level}.log').read_text()
    assert 'Pass replay complete · 67 gaps' in log and 'recorded Doppler' in log
    delivery = [s for s in log.splitlines() if s.startswith('delivery ')]
    assert not delivery or delivery == ['delivery 1798847014 authenticated=0 hex=6162337069']
    result = {'input': level, 'delivery': delivery[0] if delivery else '-'}
    for profile in ('Rapid', 'Sensitive', 'Balanced'):
        m = re.search(rf'{profile} (\d+) strong / (\d+) verified', log)
        result[profile+'_strong'],result[profile+'_verified'] = map(int,m.groups())
        assert result[profile+'_verified'] == (len(delivery) if profile == 'Rapid' else 0)
    if level in ('clean','noise'):
        assert len(delivery) == int(level=='clean')
    result.update(distribution('quiet_change',[powers[level][i]/powers['clean'][i] for i in quiet]))
    result['input_sha256'] = digest(pair / 'capture.f32le')
    results.append(result)
save('replay.tsv', results)

p = powers['clean']
w = powers['noise']
fields = [dict(row, scheduled=timeline[i]['scheduled'], gateway_id=timeline[i]['gateway_packet_ids'],
               observed_center_Hz=timeline[i]['echo_center_offset_hz']) for i,row in enumerate(record)]
for i in slots:
    fields[i].update({f'band_{level}': f'{powers[level][i]:.12g}' for level in levels[1:]})
lo,hi = ([float(r[k]) for r in record] for k in ('edge_6_8','edge_16_18'))
outer = [float(r['outer_edges_6_7_17_18']) for r in record]
sensitivity = []
for model,e in [('both',[x+y for x,y in zip(lo,hi)]), ('low',lo),('high',hi),
                ('outer',outer), ('constant',[1.]*96)]:
    factor = median(p[i]/e[i] for i in quiet)
    n = [v*factor for v in e]
    s = [x-y for x,y in zip(p,n)]  # retain negative excess
    if model=='both':
        for i in slots:
            fields[i]['N_est'] = f'{n[i]:.12g}'
            fields[i]['P_minus_N'] = f'{s[i]:.12g}'
            fields[i]['SNR_est_dB'] = fmt(db(s[i]/n[i]))
    for pool,keys in [('reported',gateway),('played',played)]:
        for level in levels[:-1]:
            scale = 0 if level=='clean' else 10**(float(level)/10)
            impaired = [a+scale*b for a,b in zip(n,w)]
            total = sum(impaired[i] for i in keys)
            pooled = sum(s[i] for i in keys)/total
            row = {'reference':model, 'subset':pool, 'count':len(keys), 'input':level,
                   'quiet_scale': f'{factor:.9g}', 'pooled_SNR_dB':fmt(db(pooled)),
                   'pooled_loss_dB':fmt(db(total/sum(n[i] for i in keys)))}
            row.update(distribution('snr',[s[i]/impaired[i] for i in keys]))
            row.update(distribution('loss',[impaired[i]/n[i] for i in keys]))
            row.update(distribution('quiet_residual',[p[i]/n[i] for i in quiet]))
            sensitivity.append(row)
save('fields.tsv', fields)
save('sensitivity.tsv', sensitivity)

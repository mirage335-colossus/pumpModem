"""Summarize native full-pass logs. No waveform processing or receiver hints."""
import argparse
import csv
import math
from pathlib import Path
from statistics import median, NormalDist

LEVELS = ('0.1','0.25','1','3')
SEEDS = range(45001,45007)


def pairs(line):
    return dict(w.split('=', 1) for w in line.split() if '=' in w)


def one(lines, prefix):
    hits = [p for p in lines if p.startswith(prefix)]
    if len(hits) != 1:
        raise ValueError(f'Expected one {prefix!r}, found {len(hits)}')
    return pairs(hits[0])


def require(condition, message):
    if not condition:
        raise ValueError(message)


def interval(success, n):
    z = NormalDist().inv_cdf(.975)
    center = (success+z*z/2)/(n+z*z)
    half = z*math.sqrt(success*(n-success)/n+z*z/4)/(n+z*z)
    return max(0,center-half), min(1,center+half)


def read_case(root, label, master, seed=None, level=None):
    lines = (root/'results'/(label+'.log')).read_text().splitlines()
    s = one(lines, 'SUMMARY ')
    header = one(lines, 'trial=')
    config = one(lines, 'manifest_calendars=')
    hashes = {row.split()[1]: row.split()[0] for row in lines[1:4]}
    require(header['trial'] == label and header['full_auto']=='0' and
            all(header[k]=='0' for k in ('shift','utc_shift','noise')), label)
    require(all(hashes[k]==master[k] for k in ('session.txt','capture.tsv')), label)
    require((hashes['capture.f32le']==master['capture.f32le']) == (seed is None), label)
    require(all(config[k]==v for k,v in dict(manifest_calendars='5', operational_index='0',
                calendars='1', looks='80', blind='7', sample_ppm='0', correction_hz='0').items()), label)
    require(s['workers']=='2' and s['route']=='CPU' and s['received']=='4447570', label)
    data = [pairs(line) for line in lines if line.startswith('receipt=0 ')]
    require(int(s['DATA'])==len(data),label)
    correct = len(data)==1 and data[0]['ordinal']=='878362836' and data[0]['payload']=='1004'
    closed = (correct and s['gui_pass_end_complete']=='1' and s['no_room']=='1'
              and s['gui_partial']=='0' and s['gui_pending']=='0' and s['complete']=='1'
              and data[0]['missing_prefix']=='0' and data[0]['missing_suffix']=='0')
    outcome = ('complete' if closed else 'partial' if correct else 'wrong' if data else 'miss')
    require(one(lines,'exit=')['exit']==('0' if closed else '1'),label)
    scout = [pairs(line) for line in lines if line.startswith('scout ') and 'supported=1' in line]
    vals = [0.] * 4
    if seed is not None:
        m = (root/'measurements'/(label+'.log')).read_text().splitlines()
        require(m[0].startswith(f'label={label} target={level} seed={seed} '),label)
        require(one(m,'samples=')['outside_unit_range']=='0',label)
        require([x for x in m if x.startswith('track=')]==['track=FW-drift','track=fine/FW-drift'],label)
        checks = [pairs(x) for x in m if x.startswith('stress=')]
        require(len(checks)==2 and all(x['seed']==str(seed) and x['gain']=='0.125' and
                x['all_samples_match']=='1' and x['stress']==label for x in checks), label)
        deltas = [pairs(x) for x in m if x.startswith('whole_delta_20hz_db=')]
        vals = [-float(x[f'whole_delta_{width}hz_db']) for x in deltas for width in (20,48)]
        require(len(vals)==4 and all(map(math.isfinite,vals)),label)
    else:
        require(closed and abs(float(s['maximum'])-9.52757167816)<1e-6,'raw source did not reproduce')
    return [label, seed or '-', level or '0', *[round(x,6) for x in vals],outcome,s['maximum'],
            s['cutoff'],scout[0]['sample'] if scout else '-',scout[0]['offset'] if scout else '-',
            data[0]['ordinal'] if data else '-',data[0]['payload'] if data else '-',hashes['capture.f32le']]


def write(path,header,rows):
    with path.open('w') as f:
        writer=csv.writer(f, delimiter='\t', lineterminator='\n')
        writer.writerow(header.split())
        writer.writerows(rows)


def main():
    p=argparse.ArgumentParser()
    p.add_argument('logdir',type=Path)
    p.add_argument('output',type=Path)
    args=p.parse_args()
    root=args.logdir
    master={k.split('/')[-1]:v for v,k in map(str.split,(Path(__file__).resolve().parents[2]/
            'desktop/inputs.sha256').read_text().splitlines()) if '/FW-raw/' in k}
    rows=[read_case(root,'raw',master)]
    summary=[]
    selected=None
    for level in LEVELS:
        cases=[read_case(root, f's{seed}d{level.replace(".","p")}',master,seed,level) for seed in SEEDS]
        rows.extend(cases)
        ok=[x for x in cases if x[7]=='complete']
        if ok:
            selected=ok[0][0]
        lo,hi=interval(len(ok),len(cases))
        losses=[x[3] for x in cases]
        summary.append([level,len(cases),len(ok),sum(x[7]=='miss' for x in cases),
                        sum(x[7]=='partial' for x in cases),sum(x[7]=='wrong' for x in cases),
                        round(lo,4),round(hi,4),min(losses),round(median(losses),6),max(losses),
                        round(median(x[6] for x in cases),6)])
    args.output.mkdir(parents=True,exist_ok=True)
    write(args.output/'cases.tsv',
          'case seed target_db loss20_db loss48_db fine_loss20_db fine_loss48_db result maximum cutoff first_scout_sample first_scout_hz address value pcm_sha256',rows)
    write(args.output/'summary.tsv',
          'target_db trials complete miss partial wrong wilson_low wilson_high min_loss20_db median_loss20_db max_loss20_db median_fine_loss48_db',summary)
    print(selected or 's45001d0p1')


if __name__=='__main__':
    main()

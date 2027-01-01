"""Compare exported linear powers with the native link forecast. No audio processing."""
import argparse
import csv
from math import cos, log10, pi, radians
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

def read(path):
    with path.open() as f:
        return list(csv.DictReader(f))

def db(x):
    return 10 * log10(x) if x > 0 else float('nan')

def linear(x):
    return 10 ** (float(x) / 10)

def path(f, r, el, installed):
    # Independent per-leg loss check. All reported budgets come from link.cpp.
    extra = 3 - db(max(linear(-12), cos(radians(el))**2)) if installed else 0
    return 20*log10(4*pi*f*r/299792.458) + 3 + 6*max(0, 1-el/30)**2 + extra

def forecast(study, src, build, antenna):
    # Reuse the test target's native link libraries. Do not rebuild the GUI,
    # overwrite test objects, or run a command through the shell.
    cmd = subprocess.check_output(['ninja','-t','commands','test_satellite_link'],
                                  cwd=build, text=True).splitlines()[-1]
    # Linux/GNU Ninja link line. Take only the libraries after the output
    # name, never the test entry point or a dependency-file option.
    args = shlex.split(next(part for part in cmd.split(' && ') if ' -o test_satellite_link ' in part))
    libraries = args[args.index('-o')+2:]
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp)/'link'
        subprocess.run([args[0], '-std=c++20', '-O2', '-ffp-contract=off', '-fno-fast-math',
                        '-I'+str(study.parents[3]/'include'), '-I'+str(study.parents[3]/'src/gui'),
                        study/'link.cpp', '-o', exe, *libraries], cwd=build, check=True)
        table = Path(temp)/'forecast.csv'
        with table.open('w') as f:
            subprocess.run([exe, src/'2027-01-01-01_15-OMM.kvn', antenna], stdout=f, check=True)
        return {int(row['epoch']): {k:float(v) for k,v in row.items()} for row in read(table)}

study = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('build_dir', type=Path)
parser.add_argument('output_track_csv', type=Path)
parser.add_argument('--auto', choices=('flat', 'tx', 'rx', 'both'), default='flat',
                    help='Apply the installed Auto antenna estimate on the selected leg(s). Default reproduces the archived flat reference.')
args = parser.parse_args()
src = study.parent/'20270101-0125/pass'
model = forecast(study,src,args.build_dir.resolve(),args.auto)
assert list(model) == list(range(1798767108,1798767600))
geom = {int(r['epoch']):r for r in read(src/'results/geometry.csv')}
for t,m in model.items():
    g = geom[t]
    assert m['PEP'] == float(g['Auto_PEP_W'])
    assert abs(m['up_loss'] - path(145965000, m['CP_range_km'],m['CP_el_deg'],args.auto in ('tx','both'))) < 1e-6
    for s in ('CP','LV','NY'):
        el, r = m[s+'_el_deg'],m[s+'_range_km']
        assert abs(el-float(g[s+('_elevation_deg' if s=='CP' else '_el_deg')])) <= .00005001
        assert abs(r-float(g[s+'_range_km'])) <= .00005001
        assert abs(m[s+'_loss_dB'] - path(435640000,r,el,args.auto in ('rx','both'))) < 1e-6
        up,down = m['up_CN0'],m[s+'_down_CN0']
        assert abs(m[s+'_combined_CN0'] + db(1/linear(up) + 1/linear(down))) < 1e-6
peak = 1798767358
sections = {
    'Whole word': lambda t: True,
    'Peak minute': lambda t: peak-30 <= t < peak+30,
    'Both >=5 deg': lambda t: min(model[t][s+'_el_deg'] for s in ('LV','NY')) >= 5,
    'Rising 40-50': lambda t: t<peak and 40<=model[t]['CP_el_deg']<50,
    'Setting 40-50': lambda t: t>=peak and 40<=model[t]['CP_el_deg']<50,
}
out = csv.writer(sys.stdout,lineterminator='\n')
out.writerow(['site','interval','width_Hz','windows','seconds','model_time_CN0','model_pooled_CN0','observed_SNR','observed_CN0','shortfall_dB','target_contrast_dB','wrong_contrast_dB'])
seconds = {}
for s in ('LV','NY'):
    rows = read(src/'snr'/f'{s}-final-series.csv')
    for bw,prefix in ((20,'frozen_'), (48,'frozen48_')):
        frames = []
        for r in rows:
            if r[prefix+'valid'] != '1':
                continue
            t = int(float(r['utc']))
            a = linear(r[prefix+'signal_plus_noise_dbfs'])
            b = linear(r[prefix+f'noise_{bw}hz_dbfs'])
            w = r['frozen_wrong_tone_contrast_db']
            frames.append((t,a,b,linear(model[t][s+'_combined_CN0']),linear(w) if w and bw==20 else None))
        totals = seconds[(s,bw)] = {}
        for t,a,b,m,w in frames:
            signal,noise = totals.get(t,(0,0))
            totals[t] = (signal+a-b,noise+b)
        for label,accept in sections.items():
            data = [row for row in frames if accept(row[0])]
            times = set(t for t,*_ in data)
            ta = sum(a for t,a,b,m,w in data)
            noise = sum(b for t,a,b,m,w in data)
            wrong = [w for t,a,b,m,w in data if w is not None]
            pred = db(sum(b*m for t,a,b,m,w in data)/noise)
            mean = db(sum(linear(model[t][s+'_combined_CN0']) for t in sorted(times))/len(times))
            snr = db((ta-noise)/noise)
            obs = snr + db(bw)
            if label == 'Whole word':
                assert len(data)=={'LV':3541,'NY':3548}[s]
                assert {int(r['tone_index']) for r in rows if r[prefix+'valid']=='1'}==set(range(192))
            vals = [mean,pred,snr,obs,pred-obs,db(ta/noise)]
            out.writerow([s,label,bw,len(data),len(times),*[round(x,4) for x in vals],
                          round(db(sum(wrong)/len(wrong)),4) if wrong else ''])
# Account for even a time-varying common uplink by transferring each
# signed Colorado measurement through the model's downlink difference.
for bw in (20,48):
    lv,ny = seconds['LV',bw],seconds['NY',bw]
    assert lv.keys()==ny.keys()==model.keys()
    for label in ('Whole word','Peak minute','Both >=5 deg'):
        accept = sections[label]
        times = [t for t in model if accept(t)]
        predicted = sum(ny[t][1]*lv[t][0]/lv[t][1] *
                        linear(model[t]['NY_combined_CN0']-model[t]['LV_combined_CN0']) for t in times)
        actual = sum(ny[t][0] for t in times)
        noise = sum(ny[t][1] for t in times)
        print(f'{label}, {bw} Hz, NY from LV {db(bw*predicted/noise):.3f} dB-Hz, '
              f'NY observed {db(bw*actual/noise):.3f} dB-Hz, residual {db(predicted/actual):.3f} dB',
              file=sys.stderr)

# Join both sites with the same UTC and the same transmit conditions.
with args.output_track_csv.open('w') as f:
    out = csv.writer(f,lineterminator='\n')
    columns = ['CP_el_deg','PEP','up_loss','up_CN0','carrier_W','CP_combined_CN0']
    for s in ('LV','NY'):
        columns.extend(s+'_'+k for k in ('el_deg','range_km','loss_dB','combined_CN0'))
    out.writerow(['epoch','UTC',*columns,'LV_tone_CN0','NY_tone_CN0'])
    for t,m in model.items():
        tone = []
        for s in ('LV','NY'):
            signal,noise = seconds[s,20][t]
            tone.append(round(db(20*signal/noise),4) if signal>0 else '')
        out.writerow([t,geom[t]['UTC'],*[round(m[k],4) for k in columns],*tone])

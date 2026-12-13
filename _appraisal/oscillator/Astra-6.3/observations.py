"""Offline descriptive statistics on two published experiments. See README.md."""
from bisect import bisect_left
import cmath
import csv
import hashlib
import math
from pathlib import Path
import sys
import zipfile

HERE = Path(__file__).resolve().parent


def check_inputs():
    lines = (HERE / 'inputs.sha256').read_text().splitlines()
    assert {HERE / row.split()[1] for row in lines} == set((HERE / 'inputs').iterdir())
    for line in lines:
        digest, path = line.split()
        if hashlib.sha256((HERE / path).read_bytes()).hexdigest() != digest:
            raise ValueError(f"Source bytes changed for {path}")


def percentile(a, p):
    """Nearest rank. a must be sorted."""
    return a[math.ceil(p * len(a)) - 1]


def temperature_segments(rows):
    # Exclude saturated/repeated time tags and anomalous cadence. Both sides
    # of an excluded tag remain separate. Never interpolate a missing interval.
    breaks = {t for (t, _), (u, _) in zip(rows, rows[1:]) if t == u}
    segments = []
    prev = None
    for t, value in rows:
        if t in breaks:
            prev = None
            continue
        if prev is None or not 50 <= t - prev <= 160:
            segments.append([])
        segments[-1].append((t, value))
        prev = t
    return segments


def temperature_rates(segments, lag):
    for seg in segments:
        times = [t for t, v in seg]
        for i, (t, v) in enumerate(seg):
            target = t + lag * 100
            k = bisect_left(times, target, i + 1)
            j = k if k < len(seg) and target - times[k-1] > times[k] - target else k-1
            if abs(target - times[j]) <= 60:
                yield (seg[j][1] - v) * 6000 / (times[j] - t), t


def temperatures():
    print('HDC board temperature. Nominal 10 ms/slot, time in minutes from slot zero.')
    print('file rows kept segments min_C max_C')
    for path in sorted((HERE / 'inputs').glob('*.csv')):
        with path.open() as f:
            rows = [(int(d['Timeslot']), float(d['Temperature'])) for d in csv.DictReader(f)]
        assert all(a[0] <= b[0] for a, b in zip(rows, rows[1:]))
        segs = temperature_segments(rows)
        values = [v for seg in segs for t, v in seg]
        print(path.stem, len(rows), len(values), len(segs), min(values), max(values))
        print('  lag_s  n  abs_p50  abs_p95  abs_p99  min  max (C/min)  min_at  max_at')
        for lag in (10, 30, 60, 300):
            pairs = list(temperature_rates(segs, lag))
            r = sorted(abs(a) for a, t in pairs)
            lo, hi = min(pairs), max(pairs)
            stats = [percentile(r, p) for p in (.5, .95, .99)] + [lo[0], hi[0]]
            print(' ', lag, len(r), *(f'{x:.4f}' for x in stats),
                  f'{lo[1]/6000:.2f}', f'{hi[1]/6000:.2f}')


def read_timing(data):
    hdr, sample_text = data.decode('ascii').split('TIC 72000 1\r\n')
    for field in ('"Sample Interval" 0.05', '"Input Freq" 10E6', '"Phase" True',
                  '"Instrument" TinyPFA', '"Scale Factor" 1.0'):
        if field not in hdr:
            raise ValueError('Unexpected TimeLab settings')
    x = [float(value) for value in sample_text.split()]
    assert len(x) == 72000 and all(map(math.isfinite, x))
    if max(abs(b-a) for a, b in zip(x, x[1:])) >= 50e-9:
        raise ValueError('Check for phase wrapping or a jump')
    return x


def relative_rates(x, g, h):
    # Input time error (seconds), sampling interval 0.05 s. Results in ppb.
    y = [(b-a)*1e9 / (g/20) for a, b in zip(x, x[g:])]
    r = [(b-a)/(h/20) for a, b in zip(y, y[h:])]
    return y, r


def coherence_loss(x, hz, length, lag):
    # Ideal sampled rectangular phase average. No waveform or channel model.
    v = [cmath.exp(2j*math.pi*hz*d) for d in x]
    if lag:
        v = [b*a.conjugate() for a,b in zip(v, v[lag:])]
    acc = [0j]
    for a in v:
        acc.append(acc[-1]+a)
    return sorted(-20*math.log10(min(1., abs(b-a)/length))
                  for a,b in zip(acc, acc[length:]))


def time_errors():
    with zipfile.ZipFile(HERE / 'inputs/tim.zip') as z:
        for name in sorted(z.namelist()):
            raw = z.read(name)
            x = read_timing(raw)
            print(name, hashlib.sha256(raw).hexdigest())
            print(f'samples={len(x)} range_ns={(max(x)-min(x))*1e9:.6f} '
                  f'net_ppb={(x[-1]-x[0])*1e9*20/(len(x)-1):.8f}')
            print('gate_s lag_s max_abs_ppb %over0.1ppb n_rates abs_rate_p95 '
                  'abs_rate_max (ppb/s) %over0.05ppb/s')
            for g, h in [(1,1), (20,20), (20,200), (20,2000), (200,200), (600,600),
                         (2000,2000), (6000,6000)]:
                y, r = relative_rates(x, g, h)
                a = sorted(map(abs, r))
                print(g/20, h/20, f'{max(map(abs,y)):.7f}',
                      f'{100*sum(abs(t)>.1 for t in y)/len(y):.4f}', len(a),
                      f'{percentile(a,.95):.7f}', f'{a[-1]:.7f}',
                      f'{100*sum(t>.05 for t in a)/len(a):.4f}')
            print('equivalent_MHz aperture_s lag_s(0=single) n '
                  'loss_p50_dB loss_p95_dB worst_loss_dB')
            for hz in (30e6, 430e6):
                for t, lag in [(1,0), (10,0), (100,0), (300,0), (1,30), (10,30),
                               (10,300), (100,300), (300,600)]:
                    losses = coherence_loss(x, hz, 20*t, 20*lag)
                    print(hz/1e6, t, lag, len(losses),
                          *(f'{percentile(losses,p):.9g}' for p in (.5, .95, 1.)))


def checks():
    # A noiseless frequency ramp y=0.02*t ppb has gate-independent secants.
    x = [1e-9*.01*(i/20)**2 for i in range(601)]
    for g, h in [(1,1), (20,40), (150,50)]:
        y, r = relative_rates(x,g,h)
        assert abs(y[0] - .01*g/20) < 1e-12
        assert max(abs(v-.02) for v in r) < 1e-10
    # Constant frequency cancels in a lagged product. For a single interval
    # compare to the exact discrete geometric sum with quarter-cycle drift.
    x = [i*.25/(100*30e6) for i in range(601)]
    assert max(coherence_loss(x,30e6,100,200)) < 1e-9
    ref = -20*math.log10(math.sin(math.pi/4)/(100*math.sin(math.pi/400)))
    assert abs(max(coherence_loss(x,30e6,100,0))-ref) < 1e-9
    segments = temperature_segments([(0, 0),(100, 0),(100, 1),(200, 1),(500, 1)])
    assert [len(s) for s in segments] == [1,1,1]
    points = [[(i*100, i/60) for i in range(31)]]
    assert list(temperature_rates(points, 30)) == [(1., 0)]
    print('Ramp, lag cancellation, rectangular response, gap and units checks passed.')


if __name__ == '__main__':
    checks()
    if sys.argv[1:] != ['--checks-only']:
        check_inputs()
        temperatures()
        time_errors()

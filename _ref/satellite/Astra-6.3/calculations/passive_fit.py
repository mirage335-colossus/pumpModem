"""Two small offline inverse problems for ../passive-replay.md.

No radio, decoder, network client or operating software. Synthetic inputs
come from historical_geometry.py. The optional measured case reads the
original CORA DATA3383 v2 files obtained separately under CC BY 4.0.
"""
import csv
import hashlib
import json
from datetime import datetime, timedelta, timezone
from math import atan2, cos, degrees, hypot, pi, radians, sin
from pathlib import Path
import sys

import numpy as np
from scipy.optimize import least_squares
from sgp4 import api, exporter

from historical_geometry import Arc, C, DAY, RS2, ground, load, site, windows

# Local coordinates for inclined LEO. Scales double as illustrative prior widths.
SCALE = np.array([0.15, 0.0004, 0.05, 0.05, 0.0006, 0.0006])
ZERO = np.zeros(6)
assert api.accelerated


def coords(o):
    return np.array([degrees(o.mo + o.argpo) % 360, o.no_kozai * 720/pi,
                     degrees(o.inclo), degrees(o.nodeo),
                     o.ecco*cos(o.argpo), o.ecco*sin(o.argpo)])


def model(base, q):
    u, n, i, node, h, k = q
    e = hypot(h, k)
    assert 0 < n < 18 and e < 1 and 0 < i < 180
    w = atan2(k, h) % (2*pi)
    epoch = (base.jdsatepoch - 2433281.5) + base.jdsatepochF
    o = api.Satrec()
    o.sgp4init(api.WGS72, 'i', base.satnum, epoch, base.bstar,
               base.ndot, base.nddot, e, w, radians(i), (radians(u)-w) % (2*pi),
               pi*n/720, radians(node % 360))
    assert o.error == 0 and o.method == 'n'
    for field in ('classification', 'intldesg', 'ephtype', 'elnum', 'revnum'):
        setattr(o, field, getattr(base, field))
    return o


class Geometry:
    """Common-time one-way Doppler. UTC approximates UT1. Heights are km."""
    def __init__(self, ref, seconds, sta, hz):
        self.hz = hz
        jd, fr = api.jday(*ref.utctimetuple()[:6])
        self.day = np.full(len(seconds), jd, dtype=float)
        self.fr = np.asarray(seconds, float)/DAY + fr
        self.pos, self.vel = (np.array(x) for x in
                              zip(*(ground(sta, jd+t)[:2] for t in self.fr)))

    def shift(self, sat):
        err, pos, vel = sat.sgp4_array(self.day, self.fr)
        assert not err.any() and np.isfinite(pos).all() and np.isfinite(vel).all()
        p = pos-self.pos
        return -self.hz/C * (p*(vel-self.vel)).sum(axis=1)/np.linalg.norm(p, axis=1)


def rms(y):
    return float(np.sqrt(np.mean(y*y)))


def fit(base, seed, arc, y, design, sigma, rho, counts, free, prior=1.0):
    """Profile linear terms after block AR(1) whitening, with a diagonal prior."""
    start = np.cumsum([0] + counts[:-1])
    assert sum(counts) == len(y)

    def white(v):
        out = v.copy()
        out[1:] = (v[1:] - rho*v[:-1])/np.sqrt(1-rho*rho)
        out[start] = v[start]
        return out / sigma

    b = white(design)
    q, r = np.linalg.qr(b, mode='reduced')
    assert np.linalg.matrix_rank(r) == b.shape[1]

    def orbit(z):
        return model(base, seed + SCALE * np.pad(z, (0, 6-free)))

    def projected(z):
        v = white(y - arc.shift(orbit(z)))
        return v - q @ (q.T @ v)

    def jac(z, step):
        return np.column_stack([(projected(z+d)-projected(z-d))/(2*step)
                                for d in step*np.eye(free)])

    z = np.zeros(free)
    if free:
        result = least_squares(lambda a: np.r_[projected(a), a/prior], z,
                               jac=lambda a: np.vstack((jac(a, 1e-4), np.eye(free)/prior)),
                               bounds=(-4., 4.), max_nfev=80, method='trf')
        assert result.success and not result.active_mask.any()
        z = result.x
        j = jac(z, 1e-4)
        discrepancy = np.linalg.norm(j-jac(z, 5e-5))/np.linalg.norm(j)
        assert discrepancy < 1e-4
        sv = np.linalg.svd(j, compute_uv=False)
        print('  data singular values', ' '.join(f'{v:.4g}' for v in sv),
              f'Jacobian step check {discrepancy:.2g}')
    fitted = orbit(z)
    v = y - arc.shift(fitted)
    beta = np.linalg.solve(r, q.T @ white(v))
    return fitted, beta, v-design @ beta


def roundtrip(sat, later):
    lines = exporter.export_tle(sat)
    parsed = load('\n'.join(lines))
    assert parsed.satnum == sat.satnum
    print('  LOCAL RESEARCH ONLY, unchanged epoch and metadata, do not load for operations')
    print(' ', lines[0])
    print(' ', lines[1])
    change = later.shift(parsed)-later.shift(sat)
    print(f'  serialization-only held-out peak {max(abs(change)):.5f} Hz')
    print('  internal u_deg n_rev/day i_deg node_deg e*cos(w) e*sin(w)',
          ' '.join(f'{x:.12g}' for x in coords(sat)))
    return parsed


def synthetic():
    arc = Arc("2020-04-30T12:00:00", RS2)
    sta = site(40, -78)
    truth = arc.sat
    seed = coords(truth) + SCALE * [0.70, -0.75, 0.36, -0.20, 0.18, -0.33]
    print('Synthetic one-way carrier 435605000 Hz, site B, illustrative RS2 geometry')
    print('  reference', *[f'{x:.10g}' for x in coords(truth)])
    print('  perturbed seed', *[f'{x:.10g}' for x in seed])
    # One observation every 10 s, with no fill between passes.
    arcs = [np.arange(np.ceil(lo), hi, 10.) for lo, hi in
            windows(arc, sta, sta, 0, 4*DAY, 10, 60)][:12]
    print('  computed starts (UTC)', ', '.join(arc.utc(s[0]) for s in arcs))
    actual = lambda t: Geometry(arc.t0, t, sta, 435605000.)
    t = arcs[0]
    reference = np.array([arc.d(sta, s, 435605000.) for s in t])
    assert np.max(np.abs(actual(t).shift(model(truth, coords(truth)))-reference)) < 1e-6
    test = actual(np.concatenate(arcs[5:]))
    target = test.shift(truth)
    seed_error = test.shift(model(truth, seed))-target
    print(f'  test N={len(target)} initial RMS {rms(seed_error):.3f} peak {max(abs(seed_error)):.3f} Hz')
    sigma, rho = 0.45, 0.60
    rng = np.random.default_rng(5241)
    samples = []
    for j, t in enumerate(arcs[:5]):
        noise = rng.standard_normal(len(t))*sigma
        for m in range(1, len(t)):
            noise[m] = rho*noise[m-1] + np.sqrt(1-rho*rho)*noise[m]
        y = actual(t).shift(truth) + 90 + 3*j + 0.012*(t-t.mean()) + noise
        samples.append((t-0.20, y))  # Receiver tags are early by 200 ms.
    m = len(arcs[0])//2
    short = [(t[m-6:m+7], y[m-6:m+7]) for t, y in samples[:1]]
    for label, rows, dt, free, prior in (
            ('short-phase', short, .2, 1, 1.),
            ('short-six', short, .2, 6, 1.),
            ('pass-six', samples[:1], .2, 6, 1.),
            ('pass-six-wide', samples[:1], .2, 6, 3.),
            ('five-phase', samples, .2, 1, 1.),
            ('five-six-clock-omitted', samples, 0., 6, 1.),
            ('five-six', samples, .2, 6, 1.)):
        tags, values = (np.concatenate(x) for x in zip(*rows))
        design = np.zeros((len(tags), 2*len(rows)))
        offset = 0
        counts = []
        for j, (t, _) in enumerate(rows):
            sl = slice(offset, offset+len(t))
            design[sl, 2*j] = 1.
            design[sl, 2*j+1] = t-t.mean()
            offset += len(t)
            counts.append(len(t))
        print(label, 'N', len(tags))
        fitted, beta, resid = fit(truth, seed, actual(tags+dt), values, design,
                                  sigma, rho, counts, free, prior)
        err = test.shift(fitted)-target
        print(f'  train RF RMS {rms(resid):.3f} test geometric RMS {rms(err):.3f}'
              f' peak {max(abs(err)):.3f} Hz')
        if label == 'five-six':
            print('  offsets and slopes (Hz, Hz/s)', ' '.join(f'{v:.5f}' for v in beta))
            printed = roundtrip(fitted, test)
            print(f'  printed geometric RMS {rms(test.shift(printed)-target):.3f} Hz')


def measured(folder):
    # Reus-Bergas et al., doi:10.34810/DATA3383, version 2, original files.
    from collections import Counter
    for name, digest in [('tles.csv', '95c34d0fc956d9b19e65f72ac06809a0ea112b11d5eef7c27d1d428aaf803378'),
                         ('measurements.csv', '7e880c0a350a3a5acd4f9590735d19bcb9096c2f0f09fc7e62409a06db827464'),
                         ('metadata.json', '42c3ba9107f861be030140fda6cb4f8a4e9d9112a83a1d5a3ea1e1d0907f24a7')]:
        with (folder / name).open('rb') as f:
            assert hashlib.file_digest(f, 'sha256').hexdigest() == digest, name
    metadata = json.loads((folder/'metadata.json').read_text())
    lat, lon, height = metadata['location']
    sta = site(lat, lon, height/1000)
    with (folder/'tles.csv').open(newline='') as f:
        orbits = {r['tle_id']: load('\n'.join(r['tle_3line'].splitlines()[1:]))
                  for r in csv.DictReader(f)}
    assert len(orbits) == 123
    ref = datetime(2026, 3, 28, tzinfo=timezone.utc)
    hz = 137737500.
    # Split by satellite first, then select one channel. First sample of
    # each occupied 10-s UTC bin. Keep every available group, even short ones.
    rows, passes, previous, last_bin = [], 0, None, None
    with (folder/'measurements.csv').open(newline='') as f:
        for row in csv.DictReader(f):
            if row['satellite_name'] != 'ORBCOMM FM118':
                continue
            t = datetime.strptime(row['timestamp_utc'], '%d-%m-%Y %H:%M:%S.%f')
            s = (t.replace(tzinfo=timezone.utc)-ref).total_seconds()
            if previous is None or s-previous > 1800:
                passes += 1
            if passes > 21:
                break
            assert previous is None or s >= previous
            previous = s
            if float(row['channel_freq_hz']) != hz or int(s//10) == last_bin:
                continue
            last_bin = int(s//10)
            identity = row['tle_id']
            assert orbits[identity].satnum == 41183
            rows.append((s, float(row['doppler_measured_hz']), passes, identity))
    base = orbits['2']
    seed = coords(base)
    print('CORA DATA3383 v2, FM118, 137737500 Hz, first archived orbit ID 2')
    print('  seed', *[f'{x:.10g}' for x in seed])

    def inputs(rows):
        t, y, p, ids = zip(*rows)
        geo = Geometry(ref, t, sta, hz)
        print(' ', ref + timedelta(seconds=t[0]), 'to', ref + timedelta(seconds=t[-1]),
              f'N={len(t)}')
        print('  pass:count', sorted(Counter(p).items()), 'TLE IDs', sorted(set(ids), key=int))
        return geo, np.array(y), np.array(t), np.array(p), np.array(ids)

    train, y, times, _, train_ids = inputs([r for r in rows if r[2] <= 9])
    test, held, later, blocks, ids = inputs([r for r in rows if r[2] > 9])
    sigma = 12.0
    design = np.ones((len(y), 1))
    print(f'  raw seed train RMS {rms(y-train.shift(base)):.3f} Hz')

    def report(label, predictions):
        e = held-predictions
        print(f'  {label}: test RMS {rms(e):.3f} median-abs {np.median(abs(e)):.3f}'
              f' p95-abs {np.quantile(abs(e), .95):.3f} peak {max(abs(e)):.3f} Hz')
        print('  pass RMS', ' '.join(f'{k}:{rms(e[blocks==k]):.2f}' for k in np.unique(blocks)))

    report('frozen seed', test.shift(base))
    for free, label in [(0, 'bias'), (1, 'phase+bias'), (2, 'phase+motion+bias'), (6, 'six+bias')]:
        print(label)
        fitted, beta, res = fit(base, seed, train, y, design, sigma, 0., [len(y)], free)
        print(f'  train RMS {rms(res):.3f} Hz fitted offset {beta[0]:+.3f} Hz')
        report(label, test.shift(fitted)+beta[0])
        if free == 6:
            printed = roundtrip(fitted, test)
            report('printed six+bias', test.shift(printed)+beta[0])
            report('printed six alone', test.shift(printed))
    # Sensitivity test. A fitted timing correction need not be a clock error.
    center = (times[0]+times[-1])/2

    def timing(t, a):
        dt = a[0] if len(a) == 1 else a[0]+a[1]*(t-center)/DAY
        return Geometry(ref, t+dt, sta, hz).shift(base)

    def centered(a):
        v = y-timing(times, a)
        return v-v.mean()

    for label, bound in [('time+bias', np.array([5.])),
                         ('time+rate+bias', np.array([5., 2.]))]:
        opt = least_squares(centered, 0*bound, bounds=(-bound, bound),
                            jac=lambda a: np.stack([(centered(a+d)-centered(a-d))/.002
                                                    for d in .001*np.eye(len(a))], axis=1))
        assert opt.success and not opt.active_mask.any()
        bias = (y-timing(times, opt.x)).mean()
        print(label, 's [s/day]', ' '.join(f'{d:+.6f}' for d in opt.x),
              f'bias {bias:+.3f} Hz train RMS {rms(opt.fun):.3f} Hz')
        report(label, timing(later, opt.x)+bias)
        if len(bound) == 2:
            transfer = opt.x.copy()

    # Uses future orbit inputs, a retrospective comparator only.
    def assigned(geo, orbit_ids):
        proxy = np.zeros(len(orbit_ids))
        for identity in sorted(set(orbit_ids)):
            keep = orbit_ids == identity
            proxy[keep] = geo.shift(orbits[identity])[keep]
        return proxy

    proxy_bias = (y-assigned(train, train_ids)).mean()
    print(f'  assigned snapshots training offset {proxy_bias:+.3f} Hz')
    report('later assigned snapshots + bias', assigned(test, ids)+proxy_bias)

    # Exploratory transfer: use the FM118 time law unchanged on other
    # spacecraft. Only their own frequency intercepts use their training data.
    groups = {k: [] for k in metadata['satellites'] if k != 'ORBCOMM FM118'}
    with (folder/'measurements.csv').open(newline='') as f:
        for row in csv.DictReader(f):
            name = row['satellite_name']
            if name not in groups or float(row['channel_freq_hz']) != max(metadata['satellites'][name]):
                continue
            t = datetime.strptime(row['timestamp_utc'], '%d-%m-%Y %H:%M:%S.%f')
            s = (t.replace(tzinfo=timezone.utc)-ref).total_seconds()
            if not (times[0] <= s <= times[-1] or later[0] <= s <= later[-1]):
                continue
            g = groups[name]
            assert not g or s >= g[-1][0]
            if not g or int(s//10) != int(g[-1][0]//10):
                g.append((s, float(row['doppler_measured_hz']), row['tle_id']))
    print('Transfer of FM118 time+rate, own intercepts, RMS Hz (before, after)')
    for name, g in sorted(groups.items()):
        t, obs, orbit_ids = zip(*g)
        t, obs = np.array(t), np.array(obs)
        carrier = max(metadata['satellites'][name])
        fixed = orbits[orbit_ids[0]]
        assert all(orbits[k].satnum == fixed.satnum for k in orbit_ids)
        early = t <= times[-1]
        assert early.any() and (~early).any()
        errors = []
        for time in [t, t+transfer[0]+transfer[1]*(t-center)/DAY]:
            delta = obs-Geometry(ref, time, sta, carrier).shift(fixed)
            errors.append(rms(delta[~early]-delta[early].mean()))
        print(f'  {name} {carrier:.0f} Hz ID {orbit_ids[0]} N {early.sum()}/{(~early).sum()}'
              f' {errors[0]:.3f} {errors[1]:.3f}')


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Run with assertions enabled')
    if len(sys.argv) == 1:
        synthetic()
    elif len(sys.argv) == 2:
        measured(Path(sys.argv[1]))
    else:
        raise SystemExit('usage: passive_fit.py [CORA_original_files_directory]')

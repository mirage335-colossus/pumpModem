"""Restricted initial orbit search for ../passive-replay.md. Synthetic only.

No input TLE. Carries a local placeholder 0 solely for the SGP4 interface.
The site, reception times, signal grouping, orbit family and perfect UTC
are assumed. No claim that the coarse grid covers all possible solutions.
"""
from datetime import datetime, timezone
from math import asin, atan2, cos, degrees, pi, radians, sin
from types import SimpleNamespace

import numpy as np
from scipy.optimize import least_squares

from passive_fit import Geometry, api, coords, model, rms, site

EPOCH = datetime(2026, 1, 1, tzinfo=timezone.utc)
JD, FR = api.jday(*EPOCH.utctimetuple()[:6])
META = SimpleNamespace(jdsatepoch=JD, jdsatepochF=FR, satnum=0, bstar=0.,
                       ndot=0., nddot=0., classification='U', intldesg='',
                       ephtype=0, elnum=0, revnum=0)
SITE = site(40, -78)
HZ = 435605000.
NOISE = 1.2


def generate():
    # Assumed visible observations, deliberately away from the mask edges.
    truth = model(META, [40.95, 14.7328, 97.63, 30.7, -.0012, -.00061])
    centers = np.array([0, 42720, 48540, 82200, 88020, 130680, 136500, 170160])
    times = centers[:, None]+np.arange(-120, 121, 10)
    geometry = Geometry(EPOCH, times.ravel(), SITE, HZ)
    assert visible(geometry, truth)
    clean = geometry.shift(truth).reshape(times.shape)
    rng = np.random.default_rng(148)
    obs = clean[:4] + np.array([130, 152, 123, 160])[:, None]
    obs += rng.normal(0., NOISE, obs.shape)
    return times[:4], obs, times[4:], clean[4:], truth


def visible(geo, sat):
    # Spherical local horizon for this check only.
    err, r, _ = sat.sgp4_array(geo.day, geo.fr)
    return not err.any() and np.all(((r-geo.pos)*geo.pos).sum(axis=1) > 0)


def subtract_offsets(a):
    return a-a.mean(axis=1, keepdims=True)


def search(t, obs):
    assert t[0, t.shape[1]//2] == 0
    geo = Geometry(EPOCH, t.ravel(), SITE, HZ)
    sparse = Geometry(EPOCH, t[:, ::4].ravel(), SITE, HZ)
    x, y, z = geo.pos[t.shape[1]//2]
    phi, longitude = atan2(z, np.hypot(x, y)), atan2(y, x)
    ranked = []
    for inc in [97., 98., 99.]:
        ci, si = cos(radians(inc)), sin(radians(inc))
        a = asin(sin(phi)/si)
        for u in [a, pi-a]:
            node = longitude-atan2(ci*sin(u), cos(u))
            for dn in range(-15, 16, 5):
                O = node+radians(dn)
                # Project site onto trial plane. Angles measured from its node.
                A = x*cos(O)+y*sin(O)
                B = (-x*sin(O)+y*cos(O))*ci+z*si
                for du in [-2., 0., 2.]:
                    for j in range(151):
                        q = np.array([degrees(atan2(B, A))+du, 14+j*.01, inc,
                                      degrees(O) % 360, .0001, 0.])
                        f = sparse.shift(model(META, q)).reshape(len(t), -1)
                        ranked.append((rms(subtract_offsets(obs[:, ::4]-f)), q))
    ranked.sort(key=lambda item: item[0])
    # Keep distinct starting neighborhoods, not just duplicates of one minimum.
    seeds = []
    for score, q in ranked:
        if all(abs(q[1]-a[1]) > .025 or abs(q[0]-a[0]) > 5 or
               abs(q[3]-a[3]) > 6 for a in seeds):
            seeds.append(q)
        if len(seeds) == 12:
            break
    print('coarse trials', len(ranked), 'best sparse RMS', f'{ranked[0][0]:.3f} Hz')
    print('best coarse u,n,i,node,h,k', *(f'{v:.7g}' for v in ranked[0][1]))
    scale = np.array([2., .01, 1., 4., .001, .001])
    survivors = []
    for q in seeds:
        def residual(p):
            predicted = geo.shift(model(META, q+p*scale)).reshape(t.shape)
            return subtract_offsets(obs-predicted).ravel()/NOISE

        def jac(p):
            return np.stack([(residual(p+d)-residual(p-d))/.0002
                             for d in .0001*np.eye(6)], axis=1)

        lo = np.maximum([-3., -4., -2., -3., -5., -5.],
                        [-np.inf, (14-q[1])/.01, 97-q[2], -np.inf, -np.inf, -np.inf])
        hi = np.minimum([3., 4., 2., 3., 5., 5.],
                        [np.inf, (15.5-q[1])/.01, 99-q[2], np.inf, np.inf, np.inf])
        fit = least_squares(residual, np.zeros(6), jac=jac,
                            bounds=(lo, hi), max_nfev=80)
        sat = model(META, q+scale*fit.x)
        ok = fit.success and not fit.active_mask.any() and visible(geo, sat)
        error = rms(fit.fun)*NOISE
        print('  local train RMS', f'{error:.3f}', 'interior, converged, visible', ok)
        if ok:
            survivors.append((error, sat))
    assert survivors
    best, result = min(survivors, key=lambda item: item[0])
    print('selected using train only, RMS', f'{best:.3f} Hz')
    print('fitted offsets Hz', *(f'{b:.3f}' for b in
          (obs-geo.shift(result).reshape(t.shape)).mean(axis=1)))
    return result


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Run with assertions enabled')
    t, observations, future, target, truth = generate()
    fitted = search(t, observations)
    for label, sat in [('fitted', fitted), ('injected', truth)]:
        print(label, 'u,n,i,node,h,k', *(f'{v:.10g}' for v in coords(sat)))
    test = Geometry(EPOCH, future.ravel(), SITE, HZ)
    assert visible(test, fitted)
    error = test.shift(fitted)-target.ravel()
    print(f'held-out geometry RMS {rms(error):.3f} peak {max(abs(error)):.3f} Hz')

"""Single-radio coverage and observability calculation for ../recovery-replay.md.

No radio or demodulation. All opportunities, calibrated center measurements,
ground locations, age errors and transmitter behavior are hypothetical.
"""
from datetime import datetime, timedelta, timezone

import numpy as np
from scipy.optimize import least_squares

from historical_geometry import DAY, RS2, load, site
from passive_fit import Geometry, coords, model, rms

A, B = site(40, -90), site(40, -78)
# Off-center point inside the nominal inverting plan, only for arithmetic.
X = -23200.
D, U = 435640000. + X, 145965000. - X
TR = 7.5
TIME = datetime(2020, 4, 30, 17, tzinfo=timezone.utc)
OLD = load(RS2)
Q = coords(OLD)
LIMIT = 1050.  # 2400 Hz total width, 100 Hz guard per edge and 100 Hz signal
WHITE = 3.0
BIAS = 81.


def elevation(g, sat, sta):
    err, pos, _ = sat.sgp4_array(g.day, g.fr)
    assert not err.any()
    p = pos - g.pos
    # WGS84 geodetic normal using rotated site longitude and geodetic latitude.
    xy = g.pos[:, :2]
    normal = np.column_stack((np.cos(sta[0])*xy/np.linalg.norm(xy, axis=1)[:, None],
                              np.full(len(p), np.sin(sta[0]))))
    return np.degrees(np.arcsin((p*normal).sum(axis=1)/np.linalg.norm(p, axis=1)))


def perturb(dn, du=0.):
    return model(OLD, Q + np.array([du, dn, 0, 0, 0, 0]))


def passes(ref, duration, target):
    # Dense single-radio listening times, full FT4 frames in each 7.5 s slot.
    # Both endpoints must be visible. Track the center at nine instants.
    k = np.arange(round(duration*DAY/TR))
    middle = k*TR + .452 + 2.52
    visible = np.ones(len(k), dtype=bool)
    for sta in [A, B]:
        for delta in [-2.52, 2.52]:
            geo = Geometry(ref, middle+delta, sta, D)
            visible &= elevation(geo, target, sta) >= 10
    k, t = k[visible], middle[visible]
    group = np.cumsum(np.diff(k, prepend=-2) > 1)
    mid = Geometry(ref, t, B, D)
    sample = (t[:, None]+np.linspace(-2.52, 2.52, 9)).ravel()
    down = Geometry(ref, sample, B, D).shift(target).reshape(-1, 9)
    up = Geometry(ref, sample, A, U).shift(target).reshape(-1, 9)
    return k, t, group, mid.shift(OLD), down, up


def tile(k, n, rotate):
    return 1600.*((k + (k//n if rotate else 0)) % n - (n-1)/2)


def coverage(centers, heard):
    return np.max(np.abs(heard+BIAS-centers[:, None]), axis=1) <= LIMIT


def summarize(k, ok, phase_set):
    return ' '.join(str(np.count_nonzero(ok & (k % 4 == phase))) for phase in phase_set)


def wide(ref, k, t, down, centers, target):
    # Grid over a wider motion interval. This deliberately assumes that the
    # original epoch phase was known, and holds its value fixed.
    mask = (k % 4 == 0) & coverage(centers, down)
    noise = np.random.default_rng(772).normal(0., WHITE, len(k))
    y = down[mask, 4]+BIAS+noise[mask]
    g = Geometry(ref, t[mask], B, D)
    print('  wider motion search, phase-zero schedule, held channel N', len(y))
    later = passes(ref+timedelta(days=2), 2, target)
    gb = Geometry(ref, later[1]+2*DAY, B, D)
    ga = Geometry(ref, later[1]+2*DAY, A, D)
    for geo in [gb, ga]:
        print('    old future RMS %.2f Hz' % rms(geo.shift(OLD)-geo.shift(target)))
    def residual(x):
        z = y-g.shift(perturb(x[0]*.0001))
        return z-z.mean()
    for bound in [25., 60.]:
        edge = int(bound*10)
        grid = np.r_[np.arange(-edge, edge, 3), edge]/10
        start = min(grid, key=lambda x: rms(residual([x])))
        opt = least_squares(residual, [start], bounds=(-bound, bound),
                            jac=lambda x: ((residual(x+.0001)-residual(x-.0001))/.0002)[:, None])
        assert opt.success
        sat = perturb(opt.x[0]*.0001)
        print('    dn bound %.6f coarse %d winner %.7f refined %.9f' %
              (bound*.0001, len(grid), start*.0001, opt.x[0]*.0001),
              'train RMS %.2f' % rms(opt.fun),
              'boundary' if opt.active_mask.any() else 'interior')
        print('    future B/A RMS Hz', *(f'{rms(a.shift(sat)-a.shift(target)):.2f}'
                                        for a in (gb, ga)))


def compare(age, dn, follow=False):
    ref = TIME + timedelta(days=age)
    target = perturb(dn)
    k, t, group, pred, down, up = passes(ref, 2, target)
    # Use all slots from the start of the listening window. Visibility and the
    # schedule of the sender are never inputs to the tuning functions.
    choices = [("raw52", tile(k, 52, False)-X), ("raw52R", tile(k, 52, True)-X),
               ("track40", pred+tile(k, 40, False)-X),
               ("track40R", pred+tile(k, 40, True)-X),
               ("narrow7", pred+tile(k, 7, False)), ("park", pred)]
    print(f'gap {age} d, injected dn {dn:+.6f} rev/day, {group[-1]} common arcs')
    print('  available per 30 s phase', summarize(k, np.ones(len(k), bool), range(4)),
          'peak old error %.1f Hz' % max(abs(pred-down[:, 4])))
    for name, centers in choices:
        ok = coverage(centers, down)
        print(f'  {name:8s}', summarize(k, ok, range(4)))
    if not follow:
        if age == 21:
            wide(ref, k, t, down, choices[4][1], target)
        return
    print('  phase zero train, full frames by arc, ideal holding sender vs fixed ground')
    use = k % 4 == 0
    for name, centers in choices:
        counts = []
        for heard in (down, down-up):
            good = use & coverage(centers, heard)
            counts.append('/'.join(map(str, np.bincount(group[good], minlength=group[-1]+1)[1:])))
        print(f'  {name:8s}', *counts)
    # A real detector could miss an in-band frame or accept a false one.
    # The estimator sees only fully covered 30-s-recurrence samples in one policy.
    future = passes(ref+timedelta(days=2), 2, target)
    tf, g = future[1]+2*DAY, future[2]
    future_b, future_a = Geometry(ref, tf, B, D), Geometry(ref, tf, A, D)
    print('  next two days common slots', len(tf), 'arcs', g[-1])
    def score(sat):
        return ' '.join(f'{rms(geo.shift(sat)-geo.shift(target)):.2f}'
                        for geo in (future_b, future_a))
    print('  future geometric RMS Hz at B and A, old', score(OLD))
    for name, observed in [('held', down), ('ground', down-up)]:
        keep = use & coverage(choices[4][1], observed)
        noise = np.random.default_rng(772).normal(0., WHITE, len(k))
        y = observed[keep, 4]+BIAS+noise[keep]
        print(' ', name, 'kept', len(y), 'of', use.sum(),
              'first mid UTC', (ref+timedelta(seconds=t[keep][0])).isoformat())
        for hours in [6, 12, 48]:
            early = t[keep] < hours*3600
            if early.sum() < 4:
                print('    insufficient for trial at hour', hours, early.sum())
                continue
            gb = Geometry(ref, t[keep][early], B, D)
            ga = Geometry(ref, t[keep][early], A, U)
            for both in ([False] if name == 'held' else [False, True]):
                def build(x):
                    return perturb(.0001*x[1], .1*x[0])
                def diff(x):
                    sat = build(x)
                    d = gb.shift(sat)
                    if both:
                        d -= ga.shift(sat)
                    return y[early]-d
                def projected(x):
                    v = diff(x)
                    return np.r_[(v-v.mean())/WHITE, x/np.array([2., 6.])]
                fit = least_squares(projected, [0., 0.], bounds=([-10., -25.], [10., 25.]),
                                    jac=lambda x: np.stack([(projected(x+d)-projected(x-d))/.002
                                                            for d in .001*np.eye(2)], axis=1))
                s = build(fit.x)
                v = diff(fit.x)
                interior = fit.success and np.all(np.abs(fit.x) < np.array([10., 25.])-.0001)
                print(f'    h {hours} N {len(v)} legs {1+int(both)}',
                      'interior' if interior else 'REJECT',
                      'du_deg %.5f dn_rev_d %.8f' % (.1*fit.x[0], .0001*fit.x[1]),
                      'bias %.2f train %.2f' % (v.mean(), rms(v-v.mean())),
                      'future', score(s))
                if name == 'held' and hours == 12 and interior:
                    after = use & (t >= hours*3600)
                    parked = Geometry(ref, t, B, D).shift(s)+v.mean()
                    print('      later training interval opportunity count', after.sum(),
                          'park on update', (coverage(parked, down) & after).sum(),
                          'park on old', (coverage(pred, down) & after).sum(),
                          'unchanged search', (keep & after).sum())
                if name == 'held' and hours == 48:
                    best = s
                    assert interior
                    for sta, geo in [(B, future_b), (A, future_a)]:
                        err = geo.shift(s)-geo.shift(target)
                        print('      peak %.2f Hz, abs p95 %.2f' %
                              (max(abs(err)), np.quantile(abs(err), .95)))
                    # Future contact with independent local compensation at A and B.
                    uf = Geometry(ref, tf, A, U)
                    eu = uf.shift(target)-uf.shift(s)
                    ed = future_b.shift(target)-future_b.shift(s)
                    print('      A to B geometric residual RMS %.2f peak %.2f Hz' %
                          (rms(ed-eu), max(abs(ed-eu))))
                    # Assume one independent, unknown frequency intercept per
                    # burst. The two samples below retain only within-burst change.
                    ends = Geometry(ref, (t[keep, None]+[-2., 2.]).ravel(), B, D)
                    def increments(sat):
                        return np.diff(ends.shift(sat).reshape(-1, 2), axis=1).ravel()
                    d_obs = increments(target)+np.random.default_rng(63).normal(
                        0., np.sqrt(2.)*WHITE, len(v))
                    def change_only(x):
                        r = (d_obs-increments(build(x)))/(np.sqrt(2.)*WHITE)
                        return np.r_[r, x/np.array([2., 6.])]
                    short = least_squares(change_only, [0., 0.],
                              bounds=([-10., -25.], [10., 25.]),
                              jac=lambda x: np.stack([(change_only(x+d)-change_only(x-d))/.002
                                                      for d in .001*np.eye(2)], axis=1))
                    assert short.success and not short.active_mask.any()
                    print('      within-burst differences only, future', score(build(short.x)))
    # This comparison is evaluated after all choices are frozen.
    print('  A/B opening on next day, solution, reference, old, first full UTC slot')
    for sat in (best, target, OLD):
        first = passes(ref+timedelta(days=2), 1, sat)[0][0]
        print('   ', (ref+timedelta(days=2, seconds=TR*int(first))).isoformat())


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError("Enable assertions")
    for age in [3, 7, 21]:
        compare(age, .00037, age == 21)
    compare(21, .00350)

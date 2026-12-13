"""Theoretical interval geometry and arithmetic examples. No modem or RF data."""
from itertools import combinations, product
from math import ceil, isclose, log, log1p


def normalize(records, radius):
    windows = {}
    for time, lo, hi in records:
        a, b = windows.get(time, (-radius, radius))
        if max(lo, a) > min(hi, b):
            raise ValueError("inconsistent at a single time or outside radius")
        windows[time] = max(lo, a), min(hi, b)
    return [(t, *windows[t]) for t in sorted(windows)]


def minimum_slope(records, radius):
    points = normalize(records, radius)
    return max((max(0, l1-u0, l0-u1)/(t1-t0) for
                (t0, l0, u0), (t1, l1, u1) in combinations(points, 2)), default=0)


def feasible(records, radius, rate):
    lo, hi, last = -radius, radius, None
    for time, low, high in normalize(records, radius):
        dr = 0 if last is None else rate * (time-last)
        lo, hi = max(lo-dr, low), min(hi+dr, high)
        if lo > hi:
            return False
        last = time
    return True


def max_chord_error(sweep, delta):
    assert abs(delta) <= sweep
    return 0 if sweep == 0 else (sweep**2-delta**2)/(2*sweep)


def check():
    options = list(combinations([-3, -1, 0, 1, 3], 2)) + [(i,i) for i in range(-3,4)]
    for choices in product(options, repeat=3):
        sample = [(t,*iv) for t,iv in zip([0, 1, 3], choices)]
        rate = minimum_slope(sample, 3)
        assert feasible(sample, 3, rate+1e-10)
        if rate > 0:
            assert not feasible(sample, 3, rate-1e-10)
    assert normalize([(1, 1, 4),(1, 0, 3)], 2) == [(1, 1, 2)]
    for sample in [[(1, 3, 4)], [(0, -1, -1), (0, 1, 1)]]:
        try:
            minimum_slope(sample, 2)
        except ValueError:
            continue
        raise AssertionError(sample)
    assert max_chord_error(0,0) == 0
    # At both switching fractions the analytic envelope is attained.
    for n in range(-100,101):
        delta = n/100
        peak = max_chord_error(1, delta)
        us = [i/100 for i in range(101)] + [(1+delta)/2, (1-delta)/2]
        up, down = [], []
        for u in us:
            up.append(min(u,delta+1-u)-delta*u)
            down.append(delta*u-max(-u,delta-(1-u)))
            assert max(up[-1],down[-1]) <= 2*u*(1-u)+1e-12
        assert isclose(max(up), peak, abs_tol=1e-12)
        assert isclose(max(down), peak, abs_tol=1e-12)
    print(len(options)**3, "interval triples and 201 endpoint separations passed")


def examples():
    sample = [(0, 0, 0), (1, 0, 10), (2, 10, 10)]
    print("three windows minimum compatible slope", minimum_slope(sample,10))
    print("symmetric endpoints at 200 ppm, upper pair ratio ppm", 400/(1-200e-6))
    print("pair_ppm 4pct_ppb_s 30MHz_Hz_s 20pct_ppb_s 30MHz_Hz_s")
    for pair in [100,200,400]:
        a = pair*1000*.04/300
        print(pair, *(f'{v:.6f}' for v in [a,.03*a,5*a,.15*a]))
    print("effective_ramp_K_min opposed_pair_ppb_s at 100/430/676/1000 ppb/K")
    for ramp in [.04,.1,.5,1.,1.6,4.4,10.]:
        print(ramp, *(f'{2*ramp*b/60:.4f}' for b in (100,430,676,1000)))
    print("10 MHz pair rate lower bound ppb/s, assumed bounded timing error ps")
    print("error_ps 0.05s_gate 1s_gate 10s_gate 30s_gate")
    # Observed gate maxima from observations.txt. Error values are scenarios.
    for ps in [0,1,5,10,100]:
        print(ps, *(f'{max(0, r-4*ps*.001/g**2):.7f}' for g,r in
                   [(.05,14.03336),(1,.3996432),(10,.0179151),(30,.0026851)]))
    print("rounded_delta_bins minimum_delta_Hz global_chord_bound_Hz")
    sweep, grid = .4*393.216/(1-100e-6), 7.8125
    for k in [0, 1, 10, 18, 20, 21]:
        delta = max(0,k-1)*grid
        print(k,delta, f'{max_chord_error(sweep,delta):.4f}')
    print("zero failures, independent trials, 95% one-sided simultaneous confidence")
    for strata in (1, 6, 18):
        for miss in (.01, .001):
            n = ceil(log(.05/strata)/log1p(-miss))
            assert (1-miss)**n <= .05/strata < (1-miss)**(n-1)
            print("strata",strata,"miss",miss,"n per stratum",n)


if __name__ == '__main__':
    check()
    examples()

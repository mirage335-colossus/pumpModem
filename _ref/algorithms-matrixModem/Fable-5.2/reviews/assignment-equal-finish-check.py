#!/usr/bin/env python3
"""Theoretical check for the assignment-rebalancing review (standard library only).

Assumptions: each processor i finishes x units in a_i + b_i * x seconds when it
takes any (a_i is its fixed start-up or transfer cost, b_i its cost per unit),
work is divisible, and nothing else is shared. The closed form below is the
equal-finish allocation with exclusion: processors are admitted in order of
fixed cost while their fixed cost is below the common finish time T*.

Output of `python3 -I assignment-equal-finish-check.py` on 2026-12-09:

    closed form never above grid optimum; max grid excess 0.0073
    1000 solo [1000.0, 400.0] inverse-solo split [285.7, 714.3] makespan 371.4 | optimal [363.6, 636.4] T* 363.6 loss 2.1%
    200 solo [200.0, 320.0] inverse-solo split [123.1, 76.9] makespan 307.7 | optimal [200.0, 0.0] T* 200.0 loss 53.8%
    r=0.01: D-UCB gamma=1-sqrt(r)/4 -> 1-gamma=0.0250 (memory 40 plays); SW tau=2*sqrt(-ln r / r)=43
    r=0.001: D-UCB gamma=1-sqrt(r)/4 -> 1-gamma=0.0079 (memory 126 plays); SW tau=2*sqrt(-ln r / r)=166
    r=0.0001: D-UCB gamma=1-sqrt(r)/4 -> 1-gamma=0.0025 (memory 400 plays); SW tau=2*sqrt(-ln r / r)=607

The last three lines evaluate the discount and window lengths that Garivier
and Moulines give for a change rate r per play; they are their formulas, not a
measurement of the receiver.
"""
import random
def wf(N, a, b):
    idx = sorted(range(len(a)), key=lambda i: a[i])
    S = []; T = None
    for k in idx:
        if T is not None and a[k] >= T: break
        S.append(k)
        T = (N + sum(a[i]/b[i] for i in S)) / sum(1/b[i] for i in S)
    x = [0.0]*len(a)
    for i in S: x[i] = (T - a[i])/b[i]
    return T, x
def brute(N, a, b, steps=400):
    # 3 processors grid search
    best = 1e99
    n = len(a)
    if n == 2:
        for i in range(steps+1):
            x = [N*i/steps, N*(steps-i)/steps]
            best = min(best, max((a[j]+b[j]*x[j]) if x[j] > 0 else 0 for j in range(2)))
    else:
        for i in range(steps+1):
            for j in range(steps+1-i):
                x = [N*i/steps, N*j/steps, N*(steps-i-j)/steps]
                best = min(best, max((a[q]+b[q]*x[q]) if x[q] > 0 else 0 for q in range(3)))
    return best
random.seed(1)
worst = 0
for t in range(300):
    n = random.choice([2,3])
    a = [random.uniform(0, 400) for _ in range(n)]
    b = [random.uniform(0.05, 2) for _ in range(n)]
    N = random.uniform(10, 2000)
    T, x = wf(N, a, b); B = brute(N, a, b, 200 if n == 3 else 4000)
    assert T <= B + 1e-9, (T, B)
    worst = max(worst, (B - T)/T)
print("closed form never above grid optimum; max grid excess %.4f" % worst)
for N in (1000, 200):
    a = [0, 300]; b = [1.0, 0.1]
    t = [a[i] + b[i]*N for i in range(2)]
    s2 = t[0]/(t[0]+t[1]); x = [N*(1-s2), N*s2]
    heur = max(a[i]+b[i]*x[i] for i in range(2))
    T, xo = wf(N, a, b)
    print(N, "solo", t, "inverse-solo split", [round(v,1) for v in x], "makespan %.1f" % heur, "| optimal", [round(v,1) for v in xo], "T* %.1f" % T, "loss %.1f%%" % (100*(heur/T-1)))
import math
for r in (1e-2, 1e-3, 1e-4):
    print("r=%g: D-UCB gamma=1-sqrt(r)/4 -> 1-gamma=%.4f (memory %.0f plays); SW tau=2*sqrt(-ln r / r)=%.0f" % (r, math.sqrt(r)/4, 4/math.sqrt(r), 2*math.sqrt(-math.log(r)/r)))

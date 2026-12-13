#!/usr/bin/env python3
"""Checks of the integrators in thermal_slew_model.py against closed forms.

Run:  python3 -I check_model.py     (exit status 0 when every check passes)
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # needed under python3 -I
import thermal_slew_model as m

failures = 0


def check(name, got, expected, tolerance):
    global failures
    ok = abs(got - expected) <= tolerance * max(1.0, abs(expected))
    failures += 0 if ok else 1
    print(f"{'ok  ' if ok else 'FAIL'} {name}: got {got:.6g}, expected {expected:.6g}")


# 1. Critically damped loop, ramp disturbance of R ppb/s:
#    output R t exp(-wn t), peak R / (e wn) at t = 1 / wn.
R = 1.0
for tau in (0.5, 2.0, 15.0, 100.0, 1000.0):
    count = int(12 * tau / m.DT) + 8
    out = m.disciplined([R * index * m.DT for index in range(count)], tau, 1.0)
    peak_index = max(range(count), key=lambda index: abs(out[index]))
    check(f"ramp peak, loop time {tau} s", out[peak_index], R * tau / math.e, 0.01)

# 2. Critically damped loop, unit step: output (1 - wn t) exp(-wn t), minimum -exp(-2).
out = m.disciplined([0.0] + [1.0] * int(10 * 15.0 / m.DT), 15.0, 1.0)
check("step undershoot, loop time 15 s", min(out), -math.exp(-2.0), 0.01)

# 3. Sinusoidal disturbance well inside the loop bandwidth is attenuated as (w / wn)^2.
tau, period = 10.0, 2000.0
w = 2 * math.pi / period
values = [math.sin(w * index * m.DT) for index in range(int(6 * period / m.DT))]
out = m.disciplined(values, tau, 1.0)
tail = out[len(out) // 2:]
expected = (w * tau) ** 2 / (1 + (w * tau) ** 2)       # |s^2/(s+wn)^2| at s = jw
check("slow sinusoid attenuation", max(abs(v) for v in tail), expected, 0.02)

# 4. First-order thermal lag: a 10 K step through tau_x = 60 s reaches 63.2% at 60 s.
drive, _ = m.step(25.0, 10.0)
y = m.trajectory(m.linear(1.0), drive, 300.0, 60.0)
check("thermal lag at one time constant", y[int(60 / m.DT)] - 25.0, 10 * (1 - math.exp(-1)), 0.01)

# 5. AT-cut cubic: turning points at inflection +/- sqrt(-a1 / (3 a3)).
a1 = -0.5
law = m.at_cut(a1)
turn = math.sqrt(-a1 * 1000.0 / (3 * m.AT_CUBIC_PPB))
lo, hi = m.AT_INFLECTION_C - turn, m.AT_INFLECTION_C + turn
span = law(lo) - law(hi)
check("AT-cut turning-point separation (K)", 2 * turn, 79.68, 0.01)
check("AT-cut peak-to-peak between turning points (ppm)", span / 1000.0,
      4 * m.AT_CUBIC_PPB * turn ** 3 / 1000.0, 1e-9)

# 6. Frequency-locked loop, ramp of R ppb/s: standing error R * tau.
for tau in (10.0, 300.0):
    out = m.frequency_locked([R * index * m.DT for index in range(int(12 * tau / m.DT))], tau)
    check(f"frequency-locked ramp error, loop time {tau} s", out[-1], R * tau, 1e-4)

# 7. Triangle wave of slope S through one lag tau, settled cycle: the response
#    slope peaks at S * tanh(T / (4 tau)) for period T.
period_min, p2p, tau = 20.0, 1.3, 600.0
drive, duration = m.triangle_cycle(30.0, p2p, period_min, cycles=8)
y = m.trajectory(m.linear(1.0), drive, duration, tau)
tail = y[int(5 * period_min * 60 / m.DT):]
slope = max(abs(tail[i + 1] - tail[i]) for i in range(len(tail) - 1)) / m.DT
S = 2 * p2p / (period_min * 60.0)
check("settled triangle slope through a lag (K/s)", slope, S * math.tanh(period_min * 60.0 / (4 * tau)), 0.01)

sys.exit(1 if failures else 0)

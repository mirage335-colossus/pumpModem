#!/usr/bin/env python3
"""Theoretical calculation: frequency slew of a crystal reference under a temperature disturbance.

THEORETICAL. Nothing here is a measurement of any device. The program turns
stated assumptions (a frequency-temperature law, a thermal lag, a temperature
disturbance, and for disciplined references a loop time constant) into the
frequency trajectory they imply, and reports the largest rate of change seen
through windows of several lengths. Its purpose is to show which assumption
controls the answer and how far a quoted slew moves when an assumption moves.
Every parameter set below names the review section that supports it; see
README.md and ../../../../_ref/oscillator/Fable-5.2/.

Model
-----
  Drive temperature   D(t)    scenario-specific (step, ramp, exponential rise, cycle)
  Enclosure / board   E' = (D - E) / tau_e           (omitted when tau_e = 0)
  Resonator           X' = (E - X) / tau_x
  Frequency           y = F(X) + a_dyn * dX/dt       F = static law of the class
  Disciplined output  the loop rejects y as a disturbance of the local oscillator.
                      Phase-locked (type II), natural time 1/omega_n, damping zeta:
                        Y_out(s) = s^2 / (s^2 + 2 zeta omega_n s + omega_n^2) * Y(s)
                      It follows a steady frequency ramp with no frequency error
                      and passes only changes of the ramp rate.
                      Frequency-locked (type I), time constant tau:
                        Y_out(s) = s / (s + 1/tau) * Y(s)
                      It leaves a standing error R * tau on a ramp of R ppb/s.

Reported for each case, over the whole run:
  span(w)  = max_t |y(t + w) - y(t)|        for w in WINDOWS: the excursion E(w)
  rate(w)  = span(w) / w                    a secant rate; the one-second value
             approximates the Lipschitz constant a rate-only search bound uses
  peak     = max_t |y(t) - y(0)|; for a disciplined output max_t |y(t)|, the
             departure from the frequency the loop steers to
Cycling scenarios discard their first periods so that the figures describe the
settled cycle and not a start from rest at one extreme.

Fractional frequency is in ppb, time in seconds, temperature in degrees Celsius.

Run:  python3 -I thermal_slew_model.py            (writes results/*.md)
"""
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
DT = 0.25                      # integration step, s
WINDOWS = (1.0, 10.0, 30.0, 100.0, 300.0, 1000.0)

# --------------------------------------------------------------------------
# Static frequency-temperature laws, returning fractional frequency in ppb.
# --------------------------------------------------------------------------

AT_INFLECTION_C = 26.5         # typical AT-cut inflection temperature
AT_CUBIC_PPB = 0.105           # a3 in ppb per K^3 (1.05e-10 /K^3)


def at_cut(a1_ppm_per_k):
    """AT-cut cubic about its inflection: y = a1 dT + a3 dT^3."""
    def law(temp):
        d = temp - AT_INFLECTION_C
        return 1000.0 * a1_ppm_per_k * d + AT_CUBIC_PPB * d ** 3
    return law


def tuning_fork(turnover_c=25.0, curvature_ppm_per_k2=-0.034):
    """32.768 kHz tuning fork: y = k (T - T0)^2."""
    def law(temp):
        return 1000.0 * curvature_ppm_per_k2 * (temp - turnover_c) ** 2
    return law


def with_dip(law, centre_c, height_ppb, sigma_c):
    """Add a localised anomaly (activity dip or TCXO perturbation) to a static law.

    A Gaussian of the stated height; its steepest slope is 0.607 * height / sigma,
    reached one sigma either side of the centre.
    """
    def dipped(temp):
        return law(temp) + height_ppb * math.exp(-0.5 * ((temp - centre_c) / sigma_c) ** 2)
    return dipped


def linear(slope_ppb_per_k):
    """A reference whose residual is summarised by a local slope (TCXO, OCXO)."""
    def law(temp):
        return slope_ppb_per_k * temp
    return law


# --------------------------------------------------------------------------
# Temperature disturbances D(t), degrees Celsius. Each returns (function, duration).
# --------------------------------------------------------------------------

def ramp(start_c, rate_c_per_min, minutes, settle_minutes=20.0):
    def drive(t):
        return start_c + rate_c_per_min / 60.0 * min(t, 60.0 * minutes)
    return drive, 60.0 * (minutes + settle_minutes)


def step(start_c, delta_c, settle_minutes=30.0):
    def drive(t):
        return start_c + (delta_c if t > 0 else 0.0)
    return drive, 60.0 * settle_minutes


def exponential_rise(start_c, delta_c, tau_minutes, settle_factor=5.0):
    """Self-heating after switch-on: the internal air approaches start + delta."""
    tau = 60.0 * tau_minutes
    def drive(t):
        return start_c + delta_c * (1.0 - math.exp(-t / tau))
    return drive, settle_factor * tau


def triangle_cycle(mean_c, peak_to_peak_c, period_minutes, cycles=7):
    period = 60.0 * period_minutes
    def drive(t):
        phase = (t / period) % 1.0
        tri = 4.0 * phase - 1.0 if phase < 0.5 else 3.0 - 4.0 * phase
        return mean_c + 0.5 * peak_to_peak_c * tri
    return drive, cycles * period


def duty_cycle(base_c, delta_c, on_minutes, off_minutes, tau_minutes, cycles=6):
    """Heat source switched on and off; the internal air follows with tau."""
    tau = 60.0 * tau_minutes
    on, off = 60.0 * on_minutes, 60.0 * off_minutes
    period = on + off
    # Pre-compute the piecewise-exponential response on the integration grid.
    samples, value = [], base_c
    steps = int(cycles * period / DT) + 2
    for index in range(steps):
        t = index * DT
        target = base_c + (delta_c if (t % period) < on else 0.0)
        value += (target - value) * (1.0 - math.exp(-DT / tau))
        samples.append(value)
    def drive(t):
        return samples[min(int(t / DT), steps - 1)]
    return drive, cycles * period


# --------------------------------------------------------------------------
# Integration
# --------------------------------------------------------------------------

def trajectory(law, drive, duration, tau_x, tau_e=0.0, a_dyn_ppb_s_per_k=0.0):
    """Return the list of y(t) in ppb on the DT grid."""
    start = drive(0.0)
    enclosure = resonator = start
    decay_e = 1.0 - math.exp(-DT / tau_e) if tau_e > 0 else 1.0
    decay_x = 1.0 - math.exp(-DT / tau_x) if tau_x > 0 else 1.0
    values = []
    steps = int(duration / DT) + 1
    for index in range(steps):
        t = index * DT
        enclosure += (drive(t) - enclosure) * decay_e
        previous = resonator
        resonator += (enclosure - resonator) * decay_x
        rate = (resonator - previous) / DT
        values.append(law(resonator) + a_dyn_ppb_s_per_k * rate)
    return values


def disciplined(values, loop_time_s, zeta=1.0):
    """Output of a type-II disciplining loop for local-oscillator disturbance `values`.

    State-space form of s^2 / (s^2 + 2 zeta wn s + wn^2): with
    x1'' + 2 zeta wn x1' + wn^2 x1 = u the output is x1''. Integrated by
    fourth-order Runge-Kutta on sub-steps no longer than loop_time_s / 40,
    with the input interpolated linearly between grid points. Checked against
    the analytic ramp and step responses in check_model.py.
    """
    wn = 1.0 / loop_time_s
    substeps = max(1, int(math.ceil(DT / (loop_time_s / 40.0))))
    h = DT / substeps
    x1 = x2 = 0.0
    reference = values[0]

    def derivative(a, b, u):
        return b, u - 2.0 * zeta * wn * b - wn * wn * a

    out = [0.0]
    for index in range(1, len(values)):
        u0 = values[index - 1] - reference
        u1 = values[index] - reference
        for sub in range(substeps):
            ua = u0 + (u1 - u0) * sub / substeps
            ub = u0 + (u1 - u0) * (sub + 1) / substeps
            um = 0.5 * (ua + ub)
            k1a, k1b = derivative(x1, x2, ua)
            k2a, k2b = derivative(x1 + 0.5 * h * k1a, x2 + 0.5 * h * k1b, um)
            k3a, k3b = derivative(x1 + 0.5 * h * k2a, x2 + 0.5 * h * k2b, um)
            k4a, k4b = derivative(x1 + h * k3a, x2 + h * k3b, ub)
            x1 += h * (k1a + 2 * k2a + 2 * k3a + k4a) / 6.0
            x2 += h * (k1b + 2 * k2b + 2 * k3b + k4b) / 6.0
        out.append(u1 - 2.0 * zeta * wn * x2 - wn * wn * x1)
    return out


def frequency_locked(values, loop_time_s):
    """Output of a first-order frequency-locked loop for local-oscillator disturbance `values`.

    s / (s + 1/tau): out' = u' - out / tau. Exact for an input that is linear
    between grid points. Checked against the ramp response in check_model.py.
    """
    decay = math.exp(-DT / loop_time_s)
    gain = loop_time_s * (1.0 - decay) / DT
    out = [0.0]
    for index in range(1, len(values)):
        out.append(decay * out[-1] + gain * (values[index] - values[index - 1]))
    return out


def secant_statistics(values, absolute_peak=False):
    """max |y(t+w) - y(t)| for each window, and the peak departure.

    The peak is measured from the first value, or from zero when
    `absolute_peak` is set (a disciplined output, whose zero is the frequency
    the loop steers to). A window longer than the record gives None: there is
    no pair of instants that far apart, and zero would read as "no change".
    """
    result = {}
    for window in WINDOWS:
        lag = max(1, int(round(window / DT)))
        if lag >= len(values):
            result[window] = None
            continue
        best = 0.0
        for index in range(len(values) - lag):
            change = abs(values[index + lag] - values[index])
            if change > best:
                best = change
        result[window] = best
    origin = 0.0 if absolute_peak else values[0]
    peak = max(abs(value - origin) for value in values)
    return result, peak


# --------------------------------------------------------------------------
# Tables
# --------------------------------------------------------------------------

def fmt(value):
    if value is None:
        return "—"
    if value == 0:
        return "0"
    if abs(value) >= 100:
        return f"{value:.0f}"
    if abs(value) >= 10:
        return f"{value:.1f}"
    if abs(value) >= 1:
        return f"{value:.2f}"
    return f"{value:.2g}"


def at_slope_table():
    """Static slope of an AT-cut by first-order coefficient; no dynamics."""
    lines = ["| a1 at inflection (ppm/K) | Slope at 15 °C | 25 °C | 35 °C | 45 °C | 55 °C | 0 °C | −20 °C | 70 °C | Span over 0–50 °C (ppm) | Span over −20–70 °C (ppm) |",
             "| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |"]
    for a1 in (0.0, -0.1, -0.2, -0.3, -0.5, -0.7, -1.0, -1.5, -2.0, 0.2, 0.5):
        law = at_cut(a1)

        def slope(temp):
            d = temp - AT_INFLECTION_C
            return a1 + 3.0 * AT_CUBIC_PPB / 1000.0 * d * d

        def span(lo, hi):
            samples = [law(lo + (hi - lo) * i / 400.0) / 1000.0 for i in range(401)]
            return max(samples) - min(samples)

        lines.append(f"| {a1:+.1f} | " + " | ".join(f"{slope(t):+.2f}" for t in (15, 25, 35, 45, 55, 0, -20, 70))
                     + f" | {span(0, 50):.1f} | {span(-20, 70):.1f} |")
    return lines


def write(name, lines):
    os.makedirs(os.path.join(HERE, "results"), exist_ok=True)
    path = os.path.join(HERE, "results", name)
    with open(path, "w") as handle:
        handle.write("\n".join(lines) + "\n")
    print("wrote", path)


def run_cases(cases):
    """cases: dicts with label, law, drive, duration, tau_x, tau_e, a_dyn; optional loop
    (time in s), loop_kind ("phase" or "frequency") and skip (seconds discarded at the start)."""
    rows = []
    for case in cases:
        values = trajectory(case["law"], case["drive"], case["duration"], case["tau_x"],
                            case.get("tau_e", 0.0), case.get("a_dyn", 0.0))
        if case.get("loop"):
            if case.get("loop_kind") == "frequency":
                values = frequency_locked(values, case["loop"])
            else:
                values = disciplined(values, case["loop"], case.get("zeta", 1.0))
        values = values[int(case.get("skip", 0.0) / DT):]
        spans, peak = secant_statistics(values, absolute_peak=bool(case.get("loop")))
        rows.append((case, spans, peak))
    return rows


if __name__ == "__main__":
    import sys
    sys.path.insert(0, HERE)  # needed under python3 -I
    import cases  # parameter sets and scenario tables live in cases.py
    cases.main()

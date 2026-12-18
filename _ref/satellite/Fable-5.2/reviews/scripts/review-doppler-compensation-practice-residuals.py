#!/usr/bin/env python3
"""Derived reference numbers for review-doppler-compensation-practice.md.

THEORETICAL / DERIVED. Standard library only; run as:  python3 -I <this file>

Model and assumptions (kept deliberately simple; errors of a few percent):
  * circular orbit, spherical Earth (Re = 6371 km), mu = 398600.4418 km^3/s^2
  * NON-ROTATING Earth and a stationary ground station (Earth rotation changes
    the relative velocity by up to about 0.46/7.5 = 6 %)
  * no atmosphere/ionosphere, no oscillator error, no transponder LO error
  * Doppler D(t) = -f * rangerate / c  (one-way, first order)

What it prints:
  A. peak one-way Doppler and peak Doppler rate against altitude and pass
     maximum elevation, at 145.9 and 435.6 MHz
  B. residual left by an along-track / clock timing error delta:
     R(t) = D(t) - D(t - delta); peak offset and peak residual drift rate
  C. staircase error of a sample-and-hold (CAT) correction with update period T,
     and the step count of a threshold-triggered update ("interval" in Hz)
  D. frequency walk of a signal at the satellite under the common manual
     conventions (what a third station sees after removing its own Doppler)
  E. change of an uncorrected or residual frequency across one 160 ms tone and
     across 5 s and 13 s words
"""
import math

RE = 6371.0
MU = 398600.4418
C = 299792.458


def pass_curve(h_km, el_max_deg, f_hz, dt=0.02):
    """Return list of (t, elevation_deg, doppler_hz) for elevation >= 0."""
    r = RE + h_km
    n = math.sqrt(MU / r ** 3)
    el = math.radians(el_max_deg)
    # central angle at closest approach for the requested maximum elevation
    g0 = math.acos((RE / r) * math.cos(el)) - el
    out = []
    # half-pass duration: central angle at horizon
    psi_h = math.acos(RE / r)
    th_h = math.acos(min(1.0, math.cos(psi_h) / math.cos(g0)))
    t_h = th_h / n
    steps = int(t_h / dt)
    for i in range(-steps, steps + 1):
        t = i * dt
        th = n * t
        cpsi = math.cos(g0) * math.cos(th)
        rho = math.sqrt(RE * RE + r * r - 2 * RE * r * cpsi)
        rr = RE * r * math.cos(g0) * math.sin(th) * n / rho  # km/s
        spsi = math.sqrt(max(0.0, 1 - cpsi * cpsi))
        elev = math.degrees(math.atan2(cpsi - RE / r, spsi))
        out.append((t, elev, -f_hz * rr / C))
    return out


def peak_rate(curve, dt=0.02):
    return max(abs(curve[i + 1][2] - curve[i][2]) / dt for i in range(len(curve) - 1))


def shifted_residual(curve, delta, dt=0.02):
    k = int(round(delta / dt))
    res = [curve[i][2] - curve[i - k][2] for i in range(k, len(curve))]
    peak = max(abs(x) for x in res)
    drift = max(abs(res[i + 1] - res[i]) / dt for i in range(len(res) - 1))
    return peak, drift


def main():
    freqs = (145.9e6, 435.6e6)
    alts = (500, 800, 1200, 1500)
    els = (90, 45, 20, 10)

    print("A. Peak one-way Doppler (Hz) and peak Doppler rate (Hz/s); pass length (min, el>=0)")
    print("   alt_km  elmax   f_MHz   peak_Hz  rate_Hz/s  pass_min")
    for h in alts:
        for e in els:
            for f in freqs:
                cv = pass_curve(h, e, f)
                pk = max(abs(x[2]) for x in cv)
                print("   %5d  %5d  %6.1f  %8.0f  %9.1f  %8.1f" % (
                    h, e, f / 1e6, pk, peak_rate(cv), (cv[-1][0] - cv[0][0]) / 60))

    print()
    print("B. Residual after a timing/along-track error delta (overhead pass, elmax=90)")
    print("   alt_km  f_MHz  delta_s  peak_resid_Hz  peak_resid_drift_Hz/s")
    for h in (500, 800, 1500):
        for f in freqs:
            cv = pass_curve(h, 90, f)
            for d in (0.1, 0.5, 1.0, 2.0, 5.0, 10.0):
                pk, dr = shifted_residual(cv, d)
                print("   %5d  %6.1f  %6.1f  %12.1f  %12.2f" % (h, f / 1e6, d, pk, dr))
    print("   same, elmax=20 (moderate pass)")
    for h in (500, 800, 1500):
        for f in freqs:
            cv = pass_curve(h, 20, f)
            for d in (0.5, 1.0, 5.0):
                pk, dr = shifted_residual(cv, d)
                print("   %5d  %6.1f  %6.1f  %12.1f  %12.2f" % (h, f / 1e6, d, pk, dr))

    print()
    print("C. Sample-and-hold (stepped) correction: worst step = peak_rate * T")
    print("   alt_km  elmax  f_MHz  rate_Hz/s   T=1s   0.5s   0.2s   0.1s   steps/s at 10Hz thr  at 70Hz thr")
    for h in (500, 800, 1500):
        for e in (90, 20):
            for f in freqs:
                cv = pass_curve(h, e, f)
                rt = peak_rate(cv)
                print("   %5d  %5d  %6.1f  %8.1f  %6.1f %6.1f %6.1f %6.1f   %10.1f  %10.2f" % (
                    h, e, f / 1e6, rt, rt * 1.0, rt * 0.5, rt * 0.2, rt * 0.1, rt / 10.0, rt / 70.0))

    print()
    print("D. Walk of a signal AT THE SATELLITE when the sender tunes one band only")
    print("   (= what a third station hears after removing its own Doppler).")
    print("   Sender keeps the LOWER band (145.9 MHz) radio fixed and tunes the higher band:")
    print("   alt_km  elmax  total_walk_Hz  peak_walk_rate_Hz/s")
    for h in alts:
        for e in (90, 20):
            cv = pass_curve(h, e, 145.9e6)
            walk = max(x[2] for x in cv) - min(x[2] for x in cv)
            print("   %5d  %5d  %12.0f  %12.1f" % (h, e, walk, peak_rate(cv)))
    print("   Sender keeps the HIGHER band (435.6 MHz) radio fixed and tunes the lower band:")
    for h in alts:
        for e in (90, 20):
            cv = pass_curve(h, e, 435.6e6)
            walk = max(x[2] for x in cv) - min(x[2] for x in cv)
            print("   %5d  %5d  %12.0f  %12.1f" % (h, e, walk, peak_rate(cv)))

    print()
    print("E. Frequency change across one tone / one word at a given drift rate")
    print("   drift_Hz/s   160ms_tone_Hz   5s_word_Hz   13s_word_Hz")
    for dr in (0.1, 0.5, 1.0, 5.0, 10.0, 30.0, 50.0, 100.0, 150.0):
        print("   %9.1f   %12.2f   %10.1f   %10.1f" % (dr, dr * 0.16, dr * 5, dr * 13))

    print()
    print("F. Fractional peak Doppler (ppm) and peak rate (ppm/s), overhead pass,")
    print("   for comparison with the 3GPP NTN reference figures (24 ppm, 0.27 ppm/s at 600 km)")
    print("   alt_km  peak_ppm  peak_rate_ppm/s")
    for h in (500, 600, 800, 1200, 1500):
        cv = pass_curve(h, 90, 1e6)  # 1 MHz carrier: Hz == ppm
        print("   %5d  %8.1f  %10.3f" % (h, max(abs(x[2]) for x in cv), peak_rate(cv)))

    print()
    print("G. What a fractional frequency tolerance means at the amateur bands (Hz)")
    print("   tolerance_ppm   145.9MHz   435.6MHz   sum(145.9+435.6)")
    for ppm in (0.1, 0.2, 0.5, 1.0, 4.0):
        print("   %10.1f   %8.1f   %8.1f   %8.1f" % (
            ppm, 145.9 * ppm, 435.6 * ppm, (145.9 + 435.6) * ppm))

    print()
    print("H. Residual growth with element age, using the TLE-to-TLE variation range")
    print("   reported by Estevez (2018): 1e-3 .. 1e-2 m/s typical, 1e-1 m/s at times;")
    print("   along-track delay per day = variation * 86400 / v_orbit; residual = delay * peak rate")
    print("   alt_km  variation_m/s  delay_s/day   Hz/day@145.9   Hz/day@435.6  (overhead pass)")
    for h in (500, 800, 1500):
        v = math.sqrt(MU / (RE + h)) * 1000.0  # m/s
        r145 = peak_rate(pass_curve(h, 90, 145.9e6))
        r435 = peak_rate(pass_curve(h, 90, 435.6e6))
        for var in (1e-3, 1e-2, 1e-1):
            d = var * 86400.0 / v
            print("   %5d  %12.0e  %10.3f  %12.2f  %12.2f" % (h, var, d, d * r145, d * r435))


if __name__ == "__main__":
    main()

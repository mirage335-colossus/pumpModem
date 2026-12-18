#!/usr/bin/env python3
"""Theoretical calculation, not a measurement: energy lost by a rectangular tone
detector when the received tone is not at a constant frequency.

What it computes
  1. Loss of the matched single-bin energy of a tone of duration T under
     a static frequency error (the familiar sinc^2),
     a linear drift r across the tone (Fresnel integral; best-centred bin), and
     both together.
  2. The same for the Matrix Modem's tone durations against drift rates that
     arise on satellite passes, uncompensated and after a prediction with a
     timing error.
  3. Loss when the correction is applied as a staircase (a radio retuned in
     steps every tau seconds) instead of a smooth numerically controlled
     oscillator, for a phase-continuous synthesiser and for one whose phase is
     random after each step. Whether any particular radio is phase-continuous
     across a tuning step is a hardware question this calculation does not
     answer.

Model and assumptions
  - one constant-amplitude tone, additive noise ignored (this is signal loss,
    not a detection threshold); rectangular aperture exactly aligned in time
  - the detector takes |sum of samples * exp(-j 2 pi f0 t)|^2 at the best f0 on
    a fine grid ("best-centred"), or at the nominal bin where stated
  - leakage into neighbouring tone bins (inter-tone interference) is reported
    separately as the fraction of energy landing one spacing away
  - no fading, no timing error, no keyed-phase transitions

Run:  python3 -I tone_loss_under_residual_doppler.py > tone_loss_under_residual_doppler.out.txt
Standard library only.
"""

import cmath
import math
import random


def energy(T, phase_fn, f_probe, n=2000):
    """|1/T * integral exp(j*phase(t)) exp(-j 2 pi f_probe t) dt|^2 over [-T/2, T/2]"""
    acc = 0j
    for k in range(n):
        t = (k + 0.5) / n * T - T / 2.0
        acc += cmath.exp(1j * (phase_fn(t) - 2.0 * math.pi * f_probe * t))
    return abs(acc / n) ** 2


def best_energy(T, phase_fn, f_span, steps=81):
    best = 0.0
    for i in range(steps):
        f = -f_span + 2.0 * f_span * i / (steps - 1)
        best = max(best, energy(T, phase_fn, f, n=1200))
    return best


def db(x):
    return 10.0 * math.log10(max(x, 1e-12))


def chirp_phase(r):
    return lambda t: math.pi * r * t * t


def main():
    print(__doc__)
    print("=" * 96)
    print("TABLE 1. Static frequency error d (in units of 1/T): loss at the nominal bin = sinc^2(d),")
    print("and the energy that appears in a bin one tone spacing (1/T) away.")
    print("=" * 96)
    print("   d (bins) | loss dB | energy in adjacent bin, dB relative to full tone")
    for d in (0.05, 0.1, 0.2, 0.25, 0.3, 0.4, 0.5, 0.75, 1.0):
        s = (math.sin(math.pi * d) / (math.pi * d)) ** 2
        adj = (math.sin(math.pi * (1 - d)) / (math.pi * (1 - d))) ** 2 if d != 1.0 else 1.0
        print(f"   {d:8.2f} | {db(s):7.2f} | {db(adj):7.2f}")

    print("\n" + "=" * 96)
    print("TABLE 2. Linear drift across one tone. beta = r*T^2 = frequency swept during the tone, in bins.")
    print("Loss at the best-centred bin, and energy one bin (1/T) away from it.")
    print("=" * 96)
    print("   beta | loss dB (best bin) | adjacent bin dB")
    for beta in (0.1, 0.25, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0, 8.0, 16.0):
        T = 1.0
        ph = chirp_phase(beta)
        e0 = energy(T, ph, 0.0)
        e1 = energy(T, ph, 1.0)
        print(f"   {beta:5.2f} | {db(e0):18.2f} | {db(e1):8.2f}")

    print("\n" + "=" * 96)
    print("TABLE 3. Matrix Modem tone durations against drift rates (Hz/s). Entry: loss in dB at the")
    print("best-centred bin, with beta = r*T^2 in brackets. Drift rates: 0.2 and 2 Hz/s are residuals after")
    print("prediction with roughly 0.1 s and 1 s timing error on a low overhead pass at 435 MHz; 17, 53 and")
    print("160 Hz/s are uncompensated peak rates (see doppler_pass_kinematics.out.txt, Table 2).")
    print("=" * 96)
    rates = (0.2, 2.0, 17.0, 53.0, 160.0)
    print("   tone T s (spacing 1/T Hz) | " + " | ".join(f"{r:>7.1f} Hz/s      " for r in rates))
    for T in (0.016, 0.032, 0.064, 0.16, 0.32, 0.64, 1.28, 10.24):
        row = []
        for r in rates:
            beta = r * T * T
            if beta > 400:
                row.append(f"{'<-25':>7s} ({beta:8.1f})")
                continue
            e0 = energy(1.0, chirp_phase(beta), 0.0, n=4000)
            row.append(f"{db(e0):7.2f} ({beta:8.3f})")
        print(f"   {T:8.3f} ({1.0/T:8.3f})       | " + " | ".join(row))

    print("\n" + "=" * 96)
    print("TABLE 4. Staircase correction: the Doppler moves at r Hz/s and the correction is a frequency step")
    print("every tau seconds (mid-rise, zero mean error). Loss of one tone's energy at the nominal bin.")
    print("(a) synthesiser phase-continuous across steps; (b) phase random after each step, tone energy")
    print("averaged over 400 random draws. Column (b) is the loss of a detector that still sums coherently")
    print("over the whole tone. A receiver that knew the step instants could instead add the energies of the")
    print("pieces between steps; its loss is a noncoherent combining loss that depends on signal-to-noise")
    print("ratio and is not computed here.")
    print("=" * 96)
    random.seed(20261217)
    print("   r Hz/s | tau s  | step Hz | T s   | (a) loss dB | (b) mean loss dB")
    for r in (17.0, 53.0, 160.0):
        for tau in (0.02, 0.05, 0.1, 0.25, 1.0):
            for T in (0.032, 0.16, 1.28):
                # residual frequency: sawtooth r*((t mod tau) - tau/2); integrate to phase
                def ph_a(t, r=r, tau=tau):
                    u = t + 1000.0 * tau
                    k = math.floor(u / tau)
                    x = u - k * tau
                    return 2.0 * math.pi * r * (0.5 * x * x - 0.5 * tau * x)
                ea = energy(T, ph_a, 0.0, n=3000)
                nseg = int(math.ceil(T / tau)) + 2
                acc = 0.0
                draws = 400
                for _ in range(draws):
                    offs = [random.uniform(0.0, 2.0 * math.pi) for _ in range(nseg + 2)]
                    t0 = random.uniform(0.0, tau)

                    def ph_b(t, r=r, tau=tau, offs=offs, t0=t0, T=T):
                        u = t + T / 2.0 + t0
                        k = int(math.floor(u / tau))
                        x = u - k * tau
                        return 2.0 * math.pi * r * (0.5 * x * x - 0.5 * tau * x) + offs[k]
                    acc += energy(T, ph_b, 0.0, n=600)
                eb = acc / draws
                print(f"   {r:6.1f} | {tau:6.2f} | {r*tau:7.2f} | {T:5.3f} | {db(ea):11.2f} | {db(eb):12.2f}")


if __name__ == "__main__":
    main()

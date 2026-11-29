"""Reproduce the idealized airtime and covariance-memory calculations.

This scalar calculation has no sampled receiver, channel simulator or data
input. The physical models and decision endpoint are documented in
_ref/algorithms-matrixModem/fsk-long-duration.md.
"""

import math
from statistics import NormalDist


WORDS = 1024
CORRECT = .90
FALSE_WORD = 1 / 64 / WORDS
SAMPLE_HZ = 3200
POSITIONS = 352
DWELL_SECONDS = .16
TONE_SPACING_HZ = 6.25


def required_evidence():
    normal = NormalDist()
    separation = normal.inv_cdf(1 - FALSE_WORD) + normal.inv_cdf(CORRECT)
    coherent_energy = separation**2 / 2
    diffuse_divergence = (
        CORRECT * math.log(CORRECT / FALSE_WORD)
        + (1 - CORRECT) * math.log((1 - CORRECT) / (1 - FALSE_WORD))
    )
    return coherent_energy, diffuse_divergence


def diffuse_seconds(rho, width_hz, divergence):
    covariance_rate = 1 / SAMPLE_HZ + 1 / (width_hz * math.sqrt(math.pi))
    return 2 * divergence / (rho**2 * covariance_rate)


def lag_efficiency(width_hz, delay_seconds, lags):
    # Independent distinct rows choose from the same uniformly populated grid.
    angle = 2 * math.pi * TONE_SPACING_HZ * delay_seconds
    phases = [angle * k for k in range(POSITIONS)]
    mean_cos = math.fsum(math.cos(x) for x in phases) / POSITIONS
    mean_sin = math.fsum(math.sin(x) for x in phases) / POSITIONS
    frequency_factor = 1 + mean_cos**2 + mean_sin**2

    scale = math.pi * width_hz * DWELL_SECONDS
    # After this lag the monotone Gaussian tail is bounded by the integral
    # from the last included lag to infinity, with endpoint exp(-40) or less.
    full_lags = max(lags, math.ceil(math.sqrt(40) / scale))
    full = 1 + frequency_factor * math.fsum(
        math.exp(-(scale * lag)**2) for lag in range(1, full_lags + 1)
    )
    squared_correlation = [math.exp(-(scale * lag)**2) for lag in range(1, lags + 1)]
    taper = [1 - lag / (lags + 1) for lag in range(1, lags + 1)]
    mixed = 1 + frequency_factor * math.fsum(r * b for r, b in zip(squared_correlation, taper))
    tapered = 1 + frequency_factor * math.fsum(r * b**2 for r, b in zip(squared_correlation, taper))
    return mixed / math.sqrt(full * tapered)


def print_airtime(coherent_energy, diffuse_divergence):
    print(f"Coherent E/N0 {coherent_energy:.8f}; diffuse evidence {diffuse_divergence:.8f} nats")
    print("2 mW at -140 dBm/Hz, duration in seconds")
    print("Net loss | C/N0 dB-Hz | Known phase | Diffuse .1 Hz | Diffuse .5 Hz | Diffuse 1 Hz")
    for loss in range(150, 181, 5):
        rho = 2 * 10**((140 - loss) / 10)
        seconds = [coherent_energy / rho]
        seconds.extend(diffuse_seconds(rho, width, diffuse_divergence) for width in (.1, .5, 1.))
        cells = " | ".join(f"{value:.3f}" for value in seconds)
        print(f"{loss} | {10 * math.log10(rho):.4f} | {cells}")

    one_day = 86400
    rho_180 = 2e-4
    needed_rho = rho_180 * math.sqrt(diffuse_seconds(rho_180, .5, diffuse_divergence) / one_day)
    maximum_density = 10 * math.log10(2) - 180 - 10 * math.log10(needed_rho)
    maximum_width = 1 / (math.sqrt(math.pi) * (2 * diffuse_divergence / (one_day * rho_180**2) - 1 / SAMPLE_HZ))
    print(f"180 dB one-day conditions for the diffuse bound, .5 Hz needs N0 <= {maximum_density:.5f} dBm/Hz")
    print(f"At -140 dBm/Hz the full diffuse width must be <= {maximum_width:.9g} Hz")
    colder_rho = .02
    colder_hours = [diffuse_seconds(colder_rho, width, diffuse_divergence) / 3600 for width in (.5, 1.)]
    print(f"At -160 dBm/Hz the .5 and 1 Hz diffuse bounds are {colder_hours[0]:.4f} and {colder_hours[1]:.4f} hours")


def print_lag_efficiency():
    print("\nFull Gaussian width Hz | Delay ms | Lag limit | Deflection ratio | Power loss dB | Time factor")
    for width, delay, lags in ((.5, .001, 8), (.1, .0005, 32), (.01, .0005, 32), (.001, .0005, 32)):
        eta = lag_efficiency(width, delay, lags)
        print(f"{width:g} | {delay*1000:g} | {lags} | {eta:.8f} | {-10*math.log10(eta):.5f} | {eta**-2:.5f}")
    loss = 5 * math.log10((POSITIONS + 1) / (POSITIONS - 1))
    print(f"Pure same-row normalized energy penalty at M={POSITIONS}: {loss:.8f} dB")


if __name__ == "__main__":
    print_airtime(*required_evidence())
    print_lag_efficiency()

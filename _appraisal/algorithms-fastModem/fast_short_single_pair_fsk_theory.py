#!/usr/bin/env python3
"""Evaluate isolated-cell error for the native Short single FSK detector.

All processing here is theoretical and separate from native waveform tests.
"""
from math import atan2, comb, cos, exp, fsum, isclose, log10, pi, prod, sin, sqrt

WINDOW_SECONDS = 0.032
BANDWIDTH_HZ = 312.5
REFERENCE_HZ = 17_500
G10_WEAKEST_SNR_DB = -10.07802532391191


def sinc(value):
    return sin(pi * value) / (pi * value) if value else 1.0


def hann_transform(value):
    return 0.5 * sinc(value) + 0.25 * (sinc(value - 1) + sinc(value + 1))


def noise_covariance(bins):
    return [[{0: 1., 1: 2./3., 2: 1./6.}.get(abs(x-y), 0.) for y in bins] for x in bins]


def signal_covariance(bins, gaussian_width, center_offset_hz, points):
    # Standard normal quadrature in +/-8 sigma, with width = 2 sigma.
    distance = 16 / points
    row = [[0.] * len(bins) for _ in bins]
    for k in range(points + 1):
        z = -8 + k * distance
        trapezoid = .5 if k in (0, points) else 1.
        weight = trapezoid * distance * exp(-z*z/2) / sqrt(2*pi)
        offset = (gaussian_width * .5 * z + center_offset_hz) * WINDOW_SECONDS
        shape = [hann_transform(i - 2 - offset) for i in bins]
        for i in range(len(bins)):
            for j in range(len(bins)):
                row[i][j] += weight * shape[i] * shape[j] / (3./8.)
    return row


def cholesky(matrix):
    n = len(matrix)
    out = [[0.] * n for _ in range(n)]
    for i in range(n):
        for j in range(i + 1):
            value = matrix[i][j] - fsum(out[i][k] * out[j][k] for k in range(j))
            out[i][j] = sqrt(value) if i == j else value / out[j][j]
    return out


def eigenvalues(matrix):
    n = len(matrix)
    for _ in range(1000):
        magnitude, p, q = max((abs(matrix[i][j]), i, j)
                              for i in range(n) for j in range(i + 1, n))
        if magnitude < 1.e-13:
            return [matrix[i][i] for i in range(n)]
        app, aqq, apq = matrix[p][p], matrix[q][q], matrix[p][q]
        theta = .5 * atan2(2 * apq, aqq - app)
        c, s = cos(theta), sin(theta)
        matrix[p][p] = c*c*app - 2*c*s*apq + s*s*aqq
        matrix[q][q] = s*s*app + 2*c*s*apq + c*c*aqq
        matrix[p][q] = matrix[q][p] = 0.
        for i in range(n):
            if i not in (p, q):
                x, y = matrix[i][p], matrix[i][q]
                matrix[i][p] = matrix[p][i] = c*x - s*y
                matrix[i][q] = matrix[q][i] = s*x + c*y
    raise RuntimeError("Jacobi iteration did not converge")


def weights(matrix, signs):
    triangular = cholesky(matrix)
    n = len(matrix)
    signed = [[fsum(triangular[k][i] * signs[k] * triangular[k][j]
                     for k in range(n)) for j in range(n)] for i in range(n)]
    eigenvals = eigenvalues(signed)
    assert min(abs(x-y) for i,x in enumerate(eigenvals) for y in eigenvals[i+1:]) > 1.e-8
    return [(x, prod(x/(x-y) for j,y in enumerate(eigenvals) if j != i))
            for i,x in enumerate(eigenvals)]


def binomial_tail(n, allowed, error):
    return fsum(comb(n,k)*error**k*(1-error)**(n-k) for k in range(allowed+1, n+1))


def result(bins, width, ppm_hz, tone_ratio, points, metric):
    noise = noise_covariance(bins)
    signal = signal_covariance(bins, width, ppm_hz, points)
    ct = 10 ** (G10_WEAKEST_SNR_DB/10) * REFERENCE_HZ * WINDOW_SECONDS
    cov = [[noise[i][j] + ct * tone_ratio * signal[i][j] for j in range(len(bins))]
           for i in range(len(bins))]
    if metric == 'onset':
        coeff = weights(cov, [1] * len(bins))
        return fsum(c * exp(-(4 * len(bins))/v) for v,c in coeff)
    coeff = weights(cov, [1 if k > 0 else -1 for k in bins])
    return fsum(c for v,c in coeff if v < 0)


if __name__ == '__main__':
    tones = list(range(-5,0)) + list(range(1,6))
    detector_db = G10_WEAKEST_SNR_DB + 10 * log10(REFERENCE_HZ / BANDWIDTH_HZ)
    print(f"Weaker-tone ratio in 312.5 Hz: {detector_db:.6f} dB")
    # Sanity check: noise-only hard decisions are symmetric.
    assert isclose(result(tones, 7.2, 0., 0., 240, 'error'), .5, abs_tol=1.e-10)
    for width, offset in ((0., 0.), (7.2, -.49), (7.2, .49), (12., -.49),
                          (12., .49), (36., .49), (66., .49)):
        pair = [result(tones, width, offset, ratio, 480, 'error') for ratio in (1., 5.)]
        assert all(isclose(error, result(tones, width, offset, ratio, 240, 'error'), rel_tol=1.e-7)
                   for ratio, error in zip((1., 5.), pair))
        weak, strong = pair
        mean = fsum(pair) * .5
        tails = [binomial_tail(n, limit, mean) for n,limit in ((96,14),(192,24),(64,8))]
        onset = [result(list(range(-5,6)), width, offset, ratio, 480, 'onset') for ratio in (1., 5.)]
        print(f"width={width:4.1f} Hz offset={offset:.2f} Hz, errors {weak:.6f}/{strong:.6f}, "
              f"mean {mean:.6f}, IID opening/held/fold false-negative "
              f"{'/'.join(f'{p:.3g}' for p in tails)}, one-look onset {onset[0]:.6f}/{onset[1]:.6f}")

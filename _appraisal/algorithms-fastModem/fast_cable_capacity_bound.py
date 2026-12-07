#!/usr/bin/env python3
"""Theoretical Gaussian cable bounds, with optional measured response and idle PSD."""

import argparse
from bisect import bisect_left
import csv
from math import log10, log2
import sys


def measured_gain(path):
    with open(path, newline="") as table:
        points = [(float(row["hz"]), float(row["gain_db"]))
                  for row in csv.DictReader(table, delimiter="\t") if row["kind"] == "tone"]
    if any(a[0] >= b[0] for a, b in zip(points, points[1:])):
        raise ValueError("Tone frequencies must increase")
    frequencies, gains = zip(*points, strict=True)

    def interpolate(hz):
        right = bisect_left(frequencies, hz)
        if not 0 < right < len(frequencies):
            raise ValueError(f"Frequency {hz:g} Hz exceeds the measured response")
        fraction = (hz - frequencies[right - 1]) / (frequencies[right] - frequencies[right - 1])
        return gains[right - 1] + fraction * (gains[right] - gains[right - 1])

    midband_db = interpolate(3000.)
    return lambda hz: 10 ** ((interpolate(hz) - midband_db) / 10.)


def measured_psd(path):
    bands = []
    with open(path) as table:
        for line in table:
            fields = line.split()
            if fields and fields[0] == "noise_dbfs_per_hz":
                low, high = [float(value) for value in fields[1].split("-")]
                bands.append((low, high, 10 ** (float(fields[2]) / 10.)))
    if not bands or any(a[1] != b[0] for a, b in zip(bands, bands[1:])):
        raise ValueError("Idle spectrum must cover consecutive bands")

    def density(hz):
        for low, high, value in bands:
            if low <= hz < high:
                return value
        if hz < bands[0][0]:
            raise ValueError(f"Frequency {hz:g} Hz precedes the idle spectrum")
        # The retained survey stops at 16.5 kHz. Hold the last band's density.
        return bands[-1][2]

    return density


def frequencies(low, high):
    return (hz + .5 for hz in range(low, high))


def shannon(bandwidth, snr_db):
    return bandwidth * log2(1. + 10 ** (snr_db / 10.))


def quantizer_bound(rate, bandwidth, headroom_db):
    # Two independent full-scale, level-matched 16-bit uniform quantizers.
    step = 2. / (2 ** 16)
    in_band_noise = 2 * step * step / 12. * (2. * bandwidth / rate)
    signal = .5 * 10 ** (-headroom_db / 10.)
    snr_db = 10. * log10(signal / in_band_noise)
    return snr_db, shannon(bandwidth, snr_db)


def coloured_bound(gain, noise, low, high, scale):
    # Equal total transmit power for every band. Noise is measured at the
    # receiver. Independent frequency bins make this an ideal linear model.
    width = high - low
    inverse_gains = [scale * noise(hz) / gain(hz) for hz in frequencies(low, high)]
    flat = sum(log2(1. + 1. / (width * value)) for value in inverse_gains)
    sorted_gains = sorted(inverse_gains)
    spent_level = 1.
    water_level = 0.
    for count, value in enumerate(sorted_gains, start=1):
        spent_level += value
        water_level = spent_level / count
        if count == width or sorted_gains[count] >= water_level:
            break
    water_filled = sum(log2(water_level / value) for value in inverse_gains if value < water_level)
    inverse_noise = sum(inverse_gains)
    observed_noise = sum(scale * noise(hz) for hz in frequencies(low, high))
    enhancement_db = 10. * log10(inverse_noise / observed_noise)
    return flat, water_filled, enhancement_db


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--response")
    parser.add_argument("--noise")
    args = parser.parse_args()
    if bool(args.response) != bool(args.noise):
        parser.error("--response and --noise must be supplied together")

    writer = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
    writer.writerow(("path", "sample_hz", "low_hz", "high_hz", "power_below_full_scale_sine_db",
                     "reference_snr_db", "flat_input_bit_s", "water_filled_bit_s",
                     "noise_enhancement_db"))
    for rate in (44100, 48000):
        for headroom in (0, 6, 12):
            for low, high in ((350, 17800), (350, 18350)):
                snr, bound = quantizer_bound(rate, high - low, headroom)
                writer.writerow(("two_ideal_16_bit", rate, low, high, headroom, f"{snr:.3f}",
                                 f"{bound:.1f}", "", ""))

    for snr in (40., 50., 65., 67.49, 70.5, 80., 90.):
        for low, high in ((350, 17800), (350, 18350)):
            writer.writerow(("flat_AWGN", "", low, high, "", snr, f"{shannon(high-low, snr):.1f}", "", ""))

    if args.response:
        gain = measured_gain(args.response)
        noise = measured_psd(args.noise)
        reference = (350, 17800)
        mean_gain = sum(gain(hz) for hz in frequencies(*reference)) / (reference[1] - reference[0])
        noise_integral = sum(noise(hz) for hz in frequencies(*reference))
        for reference_snr in (40., 50., 65., 67.49, 70.5):
            scale = mean_gain / (noise_integral * 10 ** (reference_snr / 10.))
            for low, high in ((500, 17200), reference, (350, 18100), (350, 18350), (300, 19600)):
                flat, optimum, enhancement = coloured_bound(gain, noise, low, high, scale)
                writer.writerow(("measured_shape_model", "", low, high, "", reference_snr,
                                 f"{flat:.1f}", f"{optimum:.1f}", f"{enhancement:.3f}"))


if __name__ == "__main__":
    main()

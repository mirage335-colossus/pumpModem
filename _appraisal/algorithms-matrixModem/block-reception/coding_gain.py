"""Compare the native HF codebook with binary tone repetition in two oracle channels."""

import argparse
import csv
import math
from statistics import NormalDist
import sys


BITS = 10
TONES = 64
ORDINALS = 8
TARGET = 1e-3


def read_histograms(source):
    reader = csv.reader(source)
    if next(reader, None) != ["ordinal", "differing_tones", "count"]:
        raise ValueError("Expected native --coding-distance CSV")
    histograms = [{} for _ in range(ORDINALS)]
    for row in reader:
        ordinal, distance, count = map(int, row)
        if not (0 <= ordinal < ORDINALS and 1 <= distance <= TONES and count > 0):
            raise ValueError(f"Invalid coding distance entry {row}")
        if distance in histograms[ordinal]:
            raise ValueError(f"Duplicate distance {distance} at ordinal {ordinal}")
        histograms[ordinal][distance] = count
    if any(sum(histogram.values()) != (1 << BITS) - 1 for histogram in histograms):
        raise ValueError("Each ordinal must account for every nonzero input XOR difference")
    return histograms


def awgn_pair_error(distance, tone_energy):
    return 0.5 * math.erfc(math.sqrt(distance * tone_energy / 2))


def rayleigh_pair_error(distance, tone_energy):
    # The two sums are gamma variates with shape d and scales 1+gamma and 1.
    # The regularized beta I_x(d,d) is an integer binomial upper tail.
    x = 1 / (2 + tone_energy)
    n = 2 * distance - 1
    return math.fsum(math.comb(n, k) * x**k * (1 - x)**(n - k)
                     for k in range(distance, n + 1))


def matrix_union_bound(histograms, pair_error, tone_energy):
    distances = set().union(*histograms)
    errors = {distance: pair_error(distance, tone_energy) for distance in distances}
    return max(math.fsum(count * errors[distance] for distance, count in histogram.items())
               for histogram in histograms)


def binary_repetition_error(pair_error, tone_energy):
    short, long_groups = divmod(TONES, BITS)
    log_word_success = ((BITS - long_groups) * math.log1p(-pair_error(short, tone_energy))
                        + long_groups * math.log1p(-pair_error(short + 1, tone_energy)))
    return -math.expm1(log_word_success)


def first_at_or_below(score, target):
    low, high = 0.0, 1.0
    while score(high) > target:
        high *= 2
    for _ in range(56):
        mid = (low + high) / 2
        if score(mid) <= target:
            high = mid
        else:
            low = mid
    return high


def required_bit_energy(error):
    return first_at_or_below(error, TARGET) * TONES / BITS


def awgn_converse():
    # All-noise auxiliary output and the Gaussian log-likelihood-ratio test.
    normal = NormalDist()
    required_separation = -normal.inv_cdf(2**-BITS) - normal.inv_cdf(TARGET)
    return required_separation**2 / (2 * BITS)


def gamma_noise_survival(energy, tones):
    if energy <= 0:
        return 1.0
    # The Gamma survival probability at integer shape is a Poisson CDF.
    # Accumulate relative to its largest term to support long blocks.
    log_energy = math.log(energy)
    terms = [j * log_energy - math.lgamma(j + 1) for j in range(tones)]
    peak = max(terms)
    return math.exp(peak - energy) * math.fsum(math.exp(term - peak) for term in terms)


def rayleigh_required_tone_energy(tones, word_error):
    # The energy on the candidate's bins has a common-scale Gamma law.
    def noise_survival(energy):
        return gamma_noise_survival(energy, tones)

    noise_threshold = first_at_or_below(noise_survival, 2**-BITS)
    signal_lower_quantile = first_at_or_below(noise_survival, 1 - word_error)
    return noise_threshold / signal_lower_quantile - 1


def rayleigh_converse():
    return rayleigh_required_tone_energy(TONES, TARGET) * TONES / BITS


def cover_copy_bound():
    word_error = .01
    tone_energy = .1
    labels = 32
    normal = NormalDist()
    separation = -normal.inv_cdf(2**-BITS) - normal.inv_cdf(word_error)
    coherent = math.ceil(separation**2 / (2 * tone_energy))

    low, high = 0, TONES
    while rayleigh_required_tone_energy(high, word_error) > tone_energy:
        high *= 2
    while high - low > 1:
        n = (low + high) // 2
        if rayleigh_required_tone_energy(n, word_error) > tone_energy:
            low = n
        else:
            high = n
    print("Necessary counts at 1% active-word error and −10 dB per tone")
    for name, slots in (("Known-phase AWGN", coherent), ("Independent Rayleigh gains", high)):
        print(f"{name} | {slots} tone slots | {math.ceil(slots / labels)} whole label copies")


def unassisted_airtime_bound():
    correct = .9
    false_word = (1 / 64) / (1 << BITS)
    required = correct * math.log(correct / false_word)
    required += (1 - correct) * math.log((1 - correct) / (1 - false_word))
    print("Necessary observation time for 90% correct at 1/64 quiet admission")
    print("2 mW FSK | −140 dBm/Hz | stationary diffuse Gaussian taps | no instantaneous tap knowledge")
    print("Net loss | C/N0 dB-Hz | 0.5 Hz full width | 1.0 Hz full width")
    for loss in (150, 155, 160):
        db_hz = 10 * math.log10(2) - loss + 140
        rate = 10 ** (db_hz / 10)
        durations = [
            2 * required / (rate**2 * (1 / 3200 + 1 / (width * math.sqrt(math.pi))))
            for width in (.5, 1.)
        ]
        print(f"{loss} dB | {db_hz:.2f} | {durations[0]:.1f} s | {durations[1]:.1f} s")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("distance_csv", nargs="?", type=argparse.FileType(), default=sys.stdin)
    parser.add_argument("--cover-copy-bound", action="store_true",
                        help="compare necessary tone counts at −10 dB per tone")
    parser.add_argument("--unassisted-airtime-bound", action="store_true",
                        help="calculate a no-channel-knowledge observation-time bound for 2 mW")
    args = parser.parse_args()
    if args.cover_copy_bound:
        cover_copy_bound()
        return
    if args.unassisted_airtime_bound:
        unassisted_airtime_bound()
        return
    try:
        histograms = read_histograms(args.distance_csv)
    except ValueError as error:
        parser.error(str(error))

    print("10-bit words, 64 equal-energy tones, word error at most 1e-3 given a transmission.")
    print("Minimum differing tones by ordinal:", ", ".join(str(min(h)) for h in histograms))
    print("Oracle channel | Necessary Eb/N0 | Matrix sufficient Eb/N0"
          " | Binary repetition exact Eb/N0 | Gain lower bound")
    for name, pair_error, converse in (
        ("Coherent AWGN", awgn_pair_error, awgn_converse),
        ("Independent Rayleigh per tone", rayleigh_pair_error, rayleigh_converse),
    ):
        matrix = required_bit_energy(lambda energy: matrix_union_bound(histograms, pair_error, energy))
        repetition = required_bit_energy(lambda energy: binary_repetition_error(pair_error, energy))
        print(f"{name} | {10 * math.log10(converse()):.4f} dB | {10 * math.log10(matrix):.4f} dB"
              f" | {10 * math.log10(repetition):.4f} dB"
              f" | {10 * math.log10(repetition / matrix):.4f} dB")


if __name__ == "__main__":
    main()

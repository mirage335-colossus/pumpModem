#!/usr/bin/env python3
"""Reproduce source-derived oscillator slew and finite-aperture examples.

This is an arithmetic illustration of Matrix declarations, not a measurement
model or receiver simulation. Run with ``python3 -B geometry_check.py``.
"""

from dataclasses import dataclass
from math import isclose


@dataclass(frozen=True)
class Reference:
    name: str
    pairwise_offset_ppm: float
    conditions: tuple[tuple[float, float], ...]  # percent of offset, seconds


REFERENCES = (
    Reference("Free-running crystal", 100, ((1, 300), (4, 300), (20, 300))),
    Reference("CB SSB / ATS Mini V4", 40, ((2, 300), (10, 300), (20, 300))),
    Reference("IC-7100", 1, ((10, 300), (30, 300), (50, 60))),
    Reference("GPSDO XO, locked", 0.0001, ((100, 15), (100, 1), (100, 0.25))),
    Reference("GPSDO TCXO, locked", 0.0001, ((100, 30), (100, 2), (100, 0.5))),
    Reference("GPSDO OCXO, locked", 0.0001, ((100, 60), (100, 10), (100, 2))),
)

ENVIRONMENTS = ("Steady", "Auto / indoor HVAC", "Rapid thermal")
RF_TRANSLATION_HZ = 30_000_000
AUDIO_TONE_HZ = 1_550


def ppm_per_second(reference: Reference, condition: tuple[float, float]) -> float:
    percent, seconds = condition
    return reference.pairwise_offset_ppm * percent / 100 / seconds


def hz_per_second(ppm_s: float, frequency_hz: float) -> float:
    return ppm_s * 1e-6 * frequency_hz


def max_chord_departure(slew_hz_s: float, aperture_seconds: float, u: float) -> float:
    """Matrix's rate-only bound 2*S*T*u*(1-u), in Hz."""
    return 2 * slew_hz_s * aperture_seconds * u * (1 - u)


def main() -> None:
    print("Source-derived pairwise rate allowances (not observed oscillator rates)")
    print("Reference | environment | ppm/s | 30 MHz RF Hz/s | 1550 Hz audio Hz/s")
    for reference in REFERENCES:
        assert len(reference.conditions) == len(ENVIRONMENTS)
        for environment, condition in zip(ENVIRONMENTS, reference.conditions):
            rate = ppm_per_second(reference, condition)
            rf = hz_per_second(rate, RF_TRANSLATION_HZ)
            audio = hz_per_second(rate, AUDIO_TONE_HZ)
            assert min(rate, rf, audio) >= 0
            print(f"{reference.name} | {environment} | {rate:.12g} | {rf:.12g} | {audio:.12g}")

    # Matrix adds the magnitudes from independent RF and baseband references.
    # A common physical reference instead follows one correlated trajectory.
    crystal = REFERENCES[0]
    auto_ppm_s = ppm_per_second(crystal, crystal.conditions[1])
    rf_rate = hz_per_second(auto_ppm_s, RF_TRANSLATION_HZ)
    audio_rate = hz_per_second(auto_ppm_s, AUDIO_TONE_HZ)
    independent_total = rf_rate + audio_rate
    common_total = hz_per_second(auto_ppm_s, RF_TRANSLATION_HZ + AUDIO_TONE_HZ)
    assert isclose(independent_total, common_total)
    assert isclose(rf_rate, 0.4)
    assert isclose(audio_rate, 4 * 1550 / 300_000_000)
    print("\nFree-running crystal Auto example")
    print(f"One 100 ppm pairwise envelope changes by {100 * .04:.6g} ppm in 300 s")
    print(f"RF contribution at +30 MHz: {rf_rate:.12g} Hz/s")
    print(f"Audio contribution at 1550 Hz: {audio_rate:.12g} Hz/s")
    print(f"Independent magnitude sum: {independent_total:.12g} Hz/s")
    print(f"Common signed contribution with these coefficients: {common_total:.12g} Hz/s")

    # Amplitude tolerance and slew are different quantities. Two references
    # each allowed +/-200 ppm can have a 400 ppm pairwise difference.
    print("\nOffset-envelope example")
    print(f"One reference at +/-200 ppm spans {200e-6 * RF_TRANSLATION_HZ:.6g} Hz from nominal")
    print(f"Two independent +/-200 ppm references can differ by {400e-6 * RF_TRANSLATION_HZ:.6g} Hz")
    print("Neither endpoint span defines a rate without a time interval or trajectory constraint.")

    # At 48 ksample/s, 200 ppm gives 9.6 samples/s accumulated timing slip.
    sample_rate = 48_000
    sample_slip_per_second = sample_rate * 200e-6
    assert isclose(sample_slip_per_second, 9.6)
    print("\nSample-clock scale example")
    print(f"200 ppm at 48 ksample/s corresponds to {sample_slip_per_second:.6g} samples/s of timing slip")
    print("This is a rate-offset conversion, not a frequency-slew estimate.")

    # Rate-only trajectory coverage uses endpoints/chords. Its maximum
    # unobserved midpoint reversal at equal endpoints is S*T/2.
    slew, duration = 0.4, 300
    midpoint = max_chord_departure(slew, duration, 0.5)
    assert midpoint == slew * duration / 2
    for u in (0.0, 0.25, 0.5, 0.75, 1.0):
        bound = max_chord_departure(slew, duration, u)
        assert 0 <= bound <= midpoint
    print("\nGuarded aperture example")
    print(f"S={slew:g} Hz/s, T={duration:g} s gives midpoint chord-departure bound {midpoint:g} Hz")
    print("Equal endpoint frequencies do not rule out an interior reversal within this bound.")

    # A slow secant can miss an interior excursion. These triangular paths
    # have the same zero-valued endpoints and peak A at the midpoint.
    print("\nEndpoint averaging counterexample")
    for disturbance_seconds in (5, 30, 300):
        peak_hz = 1.0
        required_rate = 2 * peak_hz / disturbance_seconds
        assert isclose(required_rate * disturbance_seconds / 2, peak_hz)
        print(f"A {disturbance_seconds:g} s triangular excursion can reach {peak_hz:g} Hz and return, requiring {required_rate:g} Hz/s")
    print("Each path has equal endpoints and nonzero interior excursion.")
    print("\nAssertions passed.")


if __name__ == "__main__":
    main()

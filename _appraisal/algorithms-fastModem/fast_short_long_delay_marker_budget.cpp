// Theoretical budget for the current long-delay Short marker screen.
// Assumes equal received power and flat ambient noise in a 17.5 kHz reference.
// These are bounds for the stated flat-noise model.
#include <array>
#include <cmath>
#include <iostream>

int main() {
    constexpr double reference_hz = 17500.;
    constexpr double spacing_hz = 48000. / 8192.;
    constexpr double marker_db = 2.8;
    const auto residual = std::pow(10., -19.6 / 10.);
    const auto marker_target = std::pow(10., marker_db / 10.);

    for (const auto declared_db : std::array{0., -10., -20., -30.}) {
        const auto ambient = std::pow(10., (7. - declared_db) / 10.);
        unsigned max_tones = 0;
        for (unsigned tones = 1; tones <= 4096; ++tones) {
            // Round the total 60% bandwidth allowance up to a whole carrier.
            const auto lost = (3 * tones + 4) / 5;
            const auto surviving = static_cast<double>(tones - lost) / tones;
            const auto noise = tones * spacing_hz / reference_hz * ambient + residual;
            if (surviving / noise > marker_target) max_tones = tones;
        }
        std::cout << declared_db << " dB: " << max_tones << " tones, "
                  << max_tones * spacing_hz << " Hz\n";
    }
}

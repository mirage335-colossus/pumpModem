// Ideal white-noise calculation with a constant unknown phase and known UTC start and frequency.
// Build instructions are in the W4DEX transatlantic section of fsk-long-duration.md.

#include "datapump/crypto.hpp"
#include "datapump/matrix/modem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>

int main() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .cells_per_tone = sub9_cells_per_tone,
                          .address_mode = AddressMode::utc, .waveform = Waveform::sub9, .audio_carrier_hz = 8971.};
    const auto key = datapump::Crypto::amateur();
    const auto night_start = UtcTime{std::chrono::seconds{1'401'667'200}}; // 2014-06-02 00:00 UTC.
    const auto start = utc_data_start_at_or_after(night_start, profile.utc_opening_period());
    const auto opening = utc_opening_address(start, profile.utc_opening_period());
    constexpr double snr_db = 12.5, noise_bandwidth_hz = 46.e-6, reserve_db = 3.;
    constexpr double false_alarm_bound = 1.e-4;
    const auto word_seconds = std::chrono::duration<double>(profile.utc_slot()).count();
    const auto energy = std::pow(10., (snr_db - reserve_db) / 10.) * noise_bandwidth_hz * word_seconds;
    const auto threshold = std::log(words / false_alarm_bound);
    const auto missed_word_bound = .5 * std::erfc(std::sqrt(energy) - std::sqrt(threshold));
    std::array<double, symbols + 1> pair_bounds{};
    for (std::size_t distance = 0; distance < pair_bounds.size(); ++distance) {
        const auto correlation = 1. - double(distance) / symbols;
        pair_bounds[distance] = 1.5 * std::erfc(std::sqrt(energy * (1. - correlation * correlation) / 4.));
    }
    for (unsigned trial = 0; trial < 4; ++trial) {
        const auto schedule = make_utc_opening_schedule(profile, key, opening + trial);
        std::array<double, words> word_bounds{};
        word_bounds.fill(missed_word_bound);
        for (unsigned right = 0; right < words; ++right) {
            for (unsigned left = 0; left < right; ++left) {
                const auto distance = std::count_if(schedule.tones.begin(), schedule.tones.end(),
                    [&](const Tone& tone) { return tone.position[left] != tone.position[right]; });
                word_bounds[left] += pair_bounds[distance];
                word_bounds[right] += pair_bounds[distance];
            }
        }
        std::cout << "opening=" << opening + trial
                  << " worst_word_error_bound=" << *std::max_element(word_bounds.begin(), word_bounds.end()) << '\n';
    }
}

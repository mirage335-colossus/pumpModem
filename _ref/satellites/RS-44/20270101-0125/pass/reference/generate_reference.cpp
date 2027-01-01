#include "datapump/crypto.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/modem.hpp"

#include <chrono>
#include <cstdint>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump;
using namespace datapump::matrix;

// Usage: generate_reference OBSERVED_START_UNIX_SECONDS [TEXT]
// Fractional estimates are accepted; choose the nearest native UTC opening.
int main(int argc, char** argv) try {
    if (argc < 2 || argc > 3) throw std::runtime_error("usage: generate_reference OBSERVED_START_UNIX_SECONDS [TEXT]");
    const auto observed_ns = static_cast<std::int64_t>(std::llround(std::stod(argv[1]) * 1.e9));
    const std::string text = argc == 3 ? argv[2] : "ab3pi";
    Profile p{.copies = 6, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
              .audio_carrier_hz = 1650., .rf_shift_hz = 145967350.,
              .fec_channel = 0, .satellite_channel = SatelliteChannel::scheduled(44909),
              .coded_mfsk = true, .mfsk_looks = 160, .mfsk_blind_limit = 7};
    p.validate();
    const auto estimate = UtcTime{std::chrono::nanoseconds{observed_ns}};
    const auto after = utc_data_start_at_or_after(estimate, p);
    const auto period = p.utc_opening_period();
    const auto before = after - period;
    const auto start = before >= UtcTime{} && estimate - before <= after - estimate ? before : after;
    const auto start_seconds = std::chrono::duration<double>(start.time_since_epoch()).count();
    const std::vector<std::uint8_t> bytes(text.begin(), text.end());
    const auto payloads = encode_message(MessageKind::text, bytes);
    const auto key = Crypto::amateur();
    const double hold = p.tone_samples() / p.iq_rate_hz();
    std::cout << "# observed_start_unix_s=" << argv[1] << " snapped_data_start_unix_s="
              << std::fixed << std::setprecision(9) << start_seconds << "\n"
              << "# text=" << text << " payload_words=" << payloads.size()
              << " ordinal0=" << utc_transmit_word_address(p, start, 0) << "\n"
              << "# offsets are RF Hz relative to 435636000 before configured -2600 Hz trim; amplitude is normalized native envelope\n"
              << "start_s\tend_s\trf_offset_hz\tamplitude\tword\tsymbol\tcopy\tposition\n";
    for (std::size_t word = 0; word < payloads.size(); ++word) {
        const auto ordinal = utc_transmit_word_address(p, start, word);
        std::uint16_t mask = 0;
        const auto code = make_mfsk_code(p, key, ordinal, mask);
        if (code.tones.size() != p.tone_count()) throw std::runtime_error("unexpected native tone count");
        for (std::size_t i = 0; i < code.tones.size(); ++i) {
            const auto& tone = code.tones[i];
            const auto label = code.labels[tone.symbol][payloads[word] ^ mask];
            const auto position = tone.position[label];
            const auto absolute_position = p.position_begin() + position * p.position_stride();
            const double offset = p.position_hz(absolute_position);
            const double a = word * (p.word_samples(ordinal) / p.iq_rate_hz()) + i * hold;
            std::cout << std::fixed << std::setprecision(6) << a << '\t' << a + hold << '\t'
                      << std::setprecision(3) << offset << "\t1.000000\t" << word << '\t'
                      << unsigned(tone.symbol) << '\t' << (i / symbols) << '\t' << unsigned(position) << '\n';
        }
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 2;
}

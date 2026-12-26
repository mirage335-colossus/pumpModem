#include "datapump/tunnel/transmit.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<class F>
void rejects(F&& fn, const char* message) {
    try { fn(); }
    catch (const std::exception&) { return; }
    throw std::runtime_error(message);
}

std::vector<std::uint8_t> from_hex(const std::string& hex) {
    require(hex.size() % 2 == 0, "bad test fixture hex length");
    std::vector<std::uint8_t> bytes;
    bytes.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2)
        bytes.push_back(static_cast<std::uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16)));
    return bytes;
}

std::vector<float> reference_audio(std::span<const std::uint8_t> packed, std::size_t bit_count) {
    std::vector<float> expected;
    expected.reserve(bit_count * 40);
    double phase = 0.0;
    double frequency = 1200.0;
    for (std::size_t bit_index = 0; bit_index < bit_count; ++bit_index) {
        const bool one = ((packed[bit_index / 8] >> (bit_index % 8)) & 1u) != 0;
        if (!one) frequency = frequency == 1200.0 ? 2200.0 : 1200.0;
        for (unsigned i = 0; i < 40; ++i) {
            expected.push_back(0.7f * static_cast<float>(std::sin(phase)));
            phase += 2.0 * std::numbers::pi * frequency / 48000.0;
            if (phase >= 2.0 * std::numbers::pi) phase -= 2.0 * std::numbers::pi;
        }
    }
    return expected;
}

} // namespace

int main() {
    using datapump::tunnel::transmit;
    const std::array<std::uint8_t, 3> payload{'{', '{', 'D'};
    const auto pcm = transmit("N0CALL-7", "ARISS", payload);
    // Independent wire fixture: AX.25 v2 UI command, destination C=1, source
    // C=0, repeater H=0, control=03, PID=F0, info="{{D", X.25 FCS=81bb.
    // The fully stuffed LSB-first bitstream below was generated from this
    // literal octet vector by a separate reference encoder.
    const auto wire = from_hex("82a0b488a062e09c60868298986e82a492a6a6406103f07b7b44bb81");
    require(wire.size() == 28, "bad AX.25 known-vector fixture");
    require(wire[6] == 0xe0 && wire[13] == 0x6e && wire[20] == 0x61,
            "known-vector address C/H/extension bits are inconsistent");
    require(wire[21] == 0x03 && wire[22] == 0xf0 && wire[26] == 0xbb && wire[27] == 0x81,
            "known-vector UI/PID/payload/FCS fields are inconsistent");
    constexpr std::size_t stuffed_body_bit_count = 225;
    const auto stuffed_body = from_hex("82a0b488a062e09c60868298986e82a492a6a6406103f0f5f688760301");
    require(stuffed_body.size() * 8 >= stuffed_body_bit_count &&
            stuffed_body_bit_count == wire.size() * 8 + 1,
            "bad stuffed AX.25 known-vector fixture");
    std::vector<bool> bits;
    const auto add_flag = [&bits] {
        for (unsigned bit = 0; bit < 8; ++bit) bits.push_back(((0x7e >> bit) & 1u) != 0);
    };
    for (unsigned i = 0; i < 45; ++i) add_flag();
    for (std::size_t i = 0; i < stuffed_body_bit_count; ++i)
        bits.push_back(((stuffed_body[i / 8] >> (i % 8)) & 1u) != 0);
    for (unsigned i = 0; i < 3; ++i) add_flag();
    std::vector<std::uint8_t> packed((bits.size() + 7) / 8, 0);
    for (std::size_t i = 0; i < bits.size(); ++i)
        if (bits[i]) packed[i / 8] |= static_cast<std::uint8_t>(1u << (i % 8));
    const auto expected = reference_audio(packed, bits.size());
    require(pcm.size() == expected.size(), "TX sample count differs from full AX.25 wire vector");
    for (std::size_t i = 0; i < expected.size(); ++i)
        if (std::abs(pcm[i] - expected[i]) >= 1e-6f)
            throw std::runtime_error("Bell 202 PCM differs from full AX.25 vector at sample " + std::to_string(i));

    const auto alternate_source = transmit("N0CALL-8", "ARISS", payload);
    const auto alternate_path = transmit("N0CALL-7", "DP0SNX", payload);
    require(alternate_source != pcm, "source callsign was not encoded into the frame");
    require(alternate_path != pcm, "digipeater path was not encoded into the frame");
    require(pcm == transmit("N0CALL-7", "ARISS", payload), "TX is not deterministic");
    auto regenerated_options = datapump::tunnel::TransmitOptions{};
    regenerated_options.path_repeated = true;
    regenerated_options.opening_flags = 2;
    regenerated_options.closing_flags = 5;
    const auto regenerated = transmit("DP0SNX", "ARISS", payload, regenerated_options);
    require(regenerated != transmit("DP0SNX", "ARISS", payload),
            "simulated regenerated frame did not honor repeated-path/flag options");
    require(regenerated.size() < transmit("DP0SNX", "ARISS", payload).size(),
            "simulated short flag padding did not change frame duration");
    regenerated_options.opening_flags = 45;
    regenerated_options.closing_flags = 3;
    // Keep the repeated-path bit identical. It changes the FCS, which
    // can change the number of stuffed bits independently of audio phase.
    const auto unshifted=transmit("DP0SNX","ARISS",payload,regenerated_options);
    constexpr double initial_phase=.37;
    regenerated_options.initial_phase=initial_phase;
    const auto phased=transmit("DP0SNX","ARISS",payload,regenerated_options);
    require(phased.size()==unshifted.size(),
            "simulated initial phase changed frame duration");
    // The first opening flag starts with a zero bit, taking NRZI from mark
    // to space. The phase shift applies to the whole generated waveform.
    for(std::size_t i=0;i<40;++i) {
        const float expected_phase=.7f*static_cast<float>(std::sin(initial_phase+
            2*std::numbers::pi*2200*i/48000.));
        require(std::abs(phased[i]-expected_phase)<1e-6f,
                "simulated regenerated frame ignored initial phase");
    }
    auto phase_ignored=regenerated_options;
    phase_ignored.path_repeated=false;
    require(transmit("N0CALL-7","ARISS",payload,phase_ignored)==pcm,
            "simulated phase changed a local uplink");
    auto bad_phase=regenerated_options;
    bad_phase.initial_phase=std::numeric_limits<double>::infinity();
    rejects([&] { (void)transmit("DP0SNX","ARISS",payload,bad_phase); },
            "non-finite simulated initial phase accepted");
    bad_phase.initial_phase=-.01;
    rejects([&] { (void)transmit("DP0SNX","ARISS",payload,bad_phase); },
            "negative simulated initial phase accepted");
    bad_phase.initial_phase=2*std::numbers::pi;
    rejects([&] { (void)transmit("DP0SNX","ARISS",payload,bad_phase); },
            "out-of-range simulated initial phase accepted");

    rejects([&] { (void)transmit("n0call", "ARISS", payload); }, "lowercase source callsign accepted");
    rejects([&] { (void)transmit("N0CALL-16", "ARISS", payload); }, "out-of-range SSID accepted");
    rejects([&] { (void)transmit("N0CALL", "WIDE1-1", payload); }, "unsupported path accepted");
    rejects([&] { (void)transmit("N0CALL", "ARISS", std::span<const std::uint8_t>{}); }, "empty payload accepted");
    const std::array<std::uint8_t, 1> binary{0x80};
    rejects([&] { (void)transmit("N0CALL", "ARISS", binary); }, "non-printable payload accepted");
    auto invalid_options = datapump::tunnel::TransmitOptions{};
    invalid_options.opening_flags = 0;
    rejects([&] { (void)transmit("N0CALL", "ARISS", payload, invalid_options); }, "zero opening flags accepted");
    std::array<std::uint8_t, 257> too_long{};
    too_long.fill('A');
    rejects([&] { (void)transmit("N0CALL", "ARISS", too_long); }, "oversized APRS information field accepted");

    std::cout << "Tunnel TX checks passed\n";
}

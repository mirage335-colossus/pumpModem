#include "datapump/tunnel/transmit.hpp"
#include "datapump/tunnel/bell202.hpp"

#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace datapump::tunnel {
namespace {

constexpr std::size_t max_info_bytes = 256;
constexpr std::size_t samples_per_bit = 40;
constexpr double tau = 6.283185307179586476925286766559;

struct Address {
    std::string call;
    unsigned ssid{};
};

bool alphanumeric_upper(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

Address parse_address(std::string_view text, std::string_view what) {
    const auto dash = text.find('-');
    const auto base = text.substr(0, dash);
    if (base.empty() || base.size() > 6)
        throw std::invalid_argument(std::string(what) + " must have 1 to 6 uppercase letters or digits");
    for (const char c : base)
        if (!alphanumeric_upper(c))
            throw std::invalid_argument(std::string(what) + " contains an invalid callsign character");

    unsigned ssid = 0;
    if (dash != std::string_view::npos) {
        const auto suffix = text.substr(dash + 1);
        if (suffix.empty() || suffix.size() > 2)
            throw std::invalid_argument(std::string(what) + " has an invalid SSID");
        for (const char c : suffix) {
            if (c < '0' || c > '9')
                throw std::invalid_argument(std::string(what) + " has an invalid SSID");
            ssid = ssid * 10 + static_cast<unsigned>(c - '0');
        }
        if (ssid > 15)
            throw std::invalid_argument(std::string(what) + " SSID must be between 0 and 15");
    }
    return {std::string(base), ssid};
}

void append_address(std::vector<std::uint8_t>& frame, const Address& address,
                    bool last, bool command_or_repeated = false) {
    for (std::size_t i = 0; i < 6; ++i) {
        const auto c = i < address.call.size() ? static_cast<unsigned char>(address.call[i]) : ' ';
        frame.push_back(static_cast<std::uint8_t>(c << 1));
    }
    frame.push_back(static_cast<std::uint8_t>(0x60u | (address.ssid << 1) |
                                               (command_or_repeated ? 0x80u : 0u) |
                                               (last ? 1u : 0u)));
}

std::uint16_t fcs(std::span<const std::uint8_t> bytes) {
    std::uint16_t crc = 0xffff;
    for (const auto byte : bytes) {
        crc ^= byte;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = static_cast<std::uint16_t>((crc >> 1) ^ ((crc & 1u) ? 0x8408u : 0u));
    }
    return static_cast<std::uint16_t>(crc ^ 0xffffu);
}

std::vector<bool> framed_bits(std::span<const std::uint8_t> payload,
                              const Address& source, const Address& path,
                              TransmitOptions options) {
    // APRS uses the reserved experimental TOCALL range APZxxx.
    const Address destination{"APZDP1", 0};
    std::vector<std::uint8_t> body;
    body.reserve(16 + payload.size());
    append_address(body, destination, false, true); // UI command C bit
    append_address(body, source, false, false);
    append_address(body, path, true, options.path_repeated); // repeater H bit
    body.push_back(0x03); // UI control
    body.push_back(0xf0); // no layer 3 protocol
    body.insert(body.end(), payload.begin(), payload.end());
    const auto crc = fcs(body);
    body.push_back(static_cast<std::uint8_t>(crc & 0xffu));
    body.push_back(static_cast<std::uint8_t>(crc >> 8));

    std::vector<bool> bits;
    bits.reserve((body.size() + 2) * 8 + body.size() / 5);
    const auto append_flag = [&bits] {
        constexpr std::uint8_t flag = 0x7e;
        for (unsigned bit = 0; bit < 8; ++bit)
            bits.push_back(((flag >> bit) & 1u) != 0);
    };
    for (unsigned i = 0; i < options.opening_flags; ++i)
        append_flag();
    unsigned ones = 0;
    for (const auto byte : body) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            const bool one = ((byte >> bit) & 1u) != 0;
            bits.push_back(one);
            if (one) {
                if (++ones == 5) {
                    bits.push_back(false);
                    ones = 0;
                }
            } else {
                ones = 0;
            }
        }
    }
    for (unsigned i = 0; i < options.closing_flags; ++i)
        append_flag();
    return bits;
}

} // namespace

std::vector<float> transmit(std::string_view callsign,
                            std::string_view via,
                            std::span<const std::uint8_t> payload) {
    return transmit(callsign, via, payload, TransmitOptions{});
}

std::vector<float> transmit(std::string_view callsign,
                            std::string_view via,
                            std::span<const std::uint8_t> payload,
                            TransmitOptions options) {
    const auto tones=transmit_tones(callsign,via,payload,options);
    std::vector<float> pcm(tones.size()*samples_per_bit);
    Bell202 oscillator{options.path_repeated?options.initial_phase:0.};
    for(std::size_t i=0;i<tones.size();++i)
        oscillator.render(tones[i],std::span(pcm).subspan(i*samples_per_bit).first<samples_per_bit>());
    return pcm;
}

std::vector<std::uint8_t> transmit_tones(std::string_view callsign,std::string_view via,
                                        std::span<const std::uint8_t> payload,TransmitOptions options) {
    if (payload.empty())
        throw std::invalid_argument("Tunnel APRS payload must not be empty");
    if (payload.size() > max_info_bytes)
        throw std::length_error("Tunnel APRS payload exceeds 256 bytes");
    if (options.opening_flags == 0 || options.opening_flags > 64 ||
        options.closing_flags == 0 || options.closing_flags > 16)
        throw std::invalid_argument("Tunnel APRS flag counts must be 1..64 opening and 1..16 closing");
    if (!std::isfinite(options.initial_phase) || options.initial_phase < 0 ||
        options.initial_phase >= tau)
        throw std::invalid_argument("Tunnel simulated Bell 202 initial phase must be in [0, 2*pi)");
    for (const auto byte : payload)
        if (byte < 0x20 || byte > 0x7e)
            throw std::invalid_argument("Tunnel APRS payload must contain printable ASCII bytes");

    const auto source = parse_address(callsign, "source callsign");
    if (via != "ARISS" && via != "DP0SNX")
        throw std::invalid_argument("Tunnel path must be exactly ARISS or DP0SNX");
    const auto path = parse_address(via, "digipeater path");
    const auto bits = framed_bits(payload, source, path, options);
    if (bits.size() > std::numeric_limits<std::size_t>::max() / samples_per_bit)
        throw std::length_error("Tunnel APRS audio is too large");

    std::vector<std::uint8_t> tones;
    tones.reserve(bits.size());
    bool high=false; // NRZI idle state is mark.
    for (const bool bit : bits) {
        if(!bit)high=!high;
        tones.push_back(high);
    }
    return tones;
}

} // namespace datapump::tunnel

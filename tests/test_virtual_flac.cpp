#include "datapump/virtual_radio/flac.hpp"

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace datapump::virtual_radio;

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
template<class F> void rejects(F&& f, const char* message) {
    try { f(); } catch (const std::exception&) { return; }
    throw std::runtime_error(message);
}
}

int main() {
    if (!flac_available()) {
        std::cerr << "virtual FLAC test skipped: libFLAC unavailable\n";
        return 77;
    }
    try {
        std::vector<std::int16_t> input(48'000);
        input[0] = INT16_MIN;
        input[1] = INT16_MAX;
        input[2] = -1;
        input[3] = 0;
        for (std::size_t i = 4; i < input.size(); ++i)
            input[i] = static_cast<std::int16_t>((i * 7919U) & 0xffffU);
        const auto encoded = encode_flac(input);
        require(encoded.size() >= 42, "FLAC stream too short");
        const auto decoded = decode_flac(encoded, input.size());
        require(decoded == input, "FLAC round trip changed signed PCM samples");
        require(decode_starter_flac(encoded) == input,
                "starter FLAC helper changed signed PCM samples");

        auto corrupt = encoded;
        corrupt[corrupt.size() / 2] ^= std::byte{0x20};
        rejects([&] { (void)decode_flac(corrupt, input.size()); },
                "corrupted frame must be rejected");
        auto trailing = encoded;
        trailing.push_back(std::byte{0});
        rejects([&] { (void)decode_flac(trailing, input.size()); },
                "trailing bytes must be rejected");
        auto no_md5 = encoded;
        for (std::size_t i = 26; i < 42; ++i) no_md5[i] = std::byte{0};
        rejects([&] { (void)decode_flac(no_md5, input.size()); },
                "STREAMINFO without an MD5 must be rejected");
        rejects([&] { (void)decode_flac(encoded, input.size() - 1); },
                "wrong expected sample count must be rejected");
        rejects([&] { (void)decode_flac({}, 1); }, "empty FLAC must be rejected");
        rejects([&] { (void)encode_flac({}); }, "empty PCM must be rejected");
        std::cout << "virtual FLAC exact round trip and malformed input checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

#include "datapump/fast/amateur_key.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace datapump;
using namespace datapump::fast;
namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
template<class F> void rejects(F&& action, const char* message) {
    try { action(); } catch (const Error&) { return; }
    throw std::runtime_error(message);
}
std::array<std::uint8_t, 32> key_bytes(std::string_view hex) {
    if (hex.size() != 64) throw std::runtime_error("invalid key vector width");
    std::array<std::uint8_t, 32> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::uint8_t>(std::stoul(std::string(hex.substr(i * 2, 2)), nullptr, 16));
    return bytes;
}
Bytes signature_bytes(std::string_view hex) {
    if (hex.size() != 128) throw std::runtime_error("invalid signature vector width");
    Bytes bytes(64);
    for (std::size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::uint8_t>(std::stoul(std::string(hex.substr(i * 2, 2)), nullptr, 16));
    return bytes;
}
struct Scratch {
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
        ("datapump-fast-amateur-key-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch() { std::filesystem::create_directory(dir); }
    ~Scratch() { std::error_code ignored; std::filesystem::remove_all(dir, ignored); }
};
}

int main() {
    try {
        Scratch scratch;
        const auto signing_path = scratch.dir / "signing.key";
        const auto verification_path = scratch.dir / "verification.key";
        const auto malformed_path = scratch.dir / "malformed.key";
        const auto identity_path = scratch.dir / "identity.key";
        const auto order_two_path = scratch.dir / "order-two.key";
        const auto mixed_order_path = scratch.dir / "mixed-order.key";
        const auto rfc_vector_path = scratch.dir / "rfc-vector.key";
        const auto message = Bytes{0, 1, 2, 0xff, 'F', 'a', 's', 't'};

        auto signing = AmateurKey::generate();
        check(signing.can_sign(), "generated key can sign");
        const auto signature = signing.sign(message);
        check(signature.size() == AmateurKey::signature_bytes, "signature has fixed width");
        signing.save_signing(signing_path);
        signing.save_verification(verification_path);
        rejects([&] { signing.save_verification(verification_path); },
                "keyfile save must refuse overwrite");

        auto loaded_signing = AmateurKey::load(signing_path);
        auto verifier = AmateurKey::load(verification_path);
        check(loaded_signing.can_sign() && verifier.verify(message, signature),
              "versioned keyfiles round trip");
        check(!verifier.can_sign(), "verification file has no signing authority");
        rejects([&] { verifier.sign(message); }, "verification key cannot sign");

        auto changed_message = message;
        changed_message.back() ^= 1;
        check(!verifier.verify(changed_message, signature), "modified message rejected");
        auto changed_signature = signature;
        changed_signature.front() ^= 1;
        check(!verifier.verify(message, changed_signature), "modified signature rejected");
        check(!verifier.verify(message, std::span(signature).first(signature.size() - 1)),
              "wrong signature length rejected");
        check(!AmateurKey::generate().verify(message, signature), "unrelated key rejected");

        std::filesystem::copy_file(verification_path, malformed_path);
        {
            std::ofstream output(malformed_path, std::ios::binary | std::ios::app);
            output.put('x');
        }
        rejects([&] { (void)AmateurKey::load(malformed_path); },
                "oversized keyfile rejected");

        const auto write_public_key = [](const std::filesystem::path& path,
                                         const std::array<std::uint8_t, 32>& point) {
            constexpr std::array<std::uint8_t, 8> header{'D','P','A','M','K','E','Y','1'};
            std::ofstream output(path, std::ios::binary);
            output.write(reinterpret_cast<const char*>(header.data()), header.size());
            const std::uint8_t kind = 2;
            output.put(static_cast<char>(kind));
            output.write(reinterpret_cast<const char*>(point.data()), point.size());
        };
        std::array<std::uint8_t, 32> identity{};
        identity[0] = 1;
        write_public_key(identity_path, identity);
        rejects([&] { (void)AmateurKey::load(identity_path); },
                "identity point rejected as verification key");
        std::array<std::uint8_t, 32> order_two{};
        order_two.fill(0xff);
        order_two.back() = 0x7f;
        order_two[0] = 0xec;
        write_public_key(order_two_path, order_two);
        rejects([&] { (void)AmateurKey::load(order_two_path); },
                "second low-order point rejected as verification key");

        write_public_key(mixed_order_path, key_bytes(
            "cdb267ce40c5cd45306fa5d2f29731459387dbf9eb933b7bd5aed9a765b88d4d"));
        rejects([&] { (void)AmateurKey::load(mixed_order_path); },
                "mixed-order point rejected as verification key");

        write_public_key(rfc_vector_path, key_bytes(
            "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"));
        auto rfc_verifier = AmateurKey::load(rfc_vector_path);
        const auto rfc_signature = signature_bytes(
            "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
            "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
        check(rfc_verifier.verify({}, rfc_signature), "RFC 8032 Ed25519 vector verifies");
        std::cout << "Fast AMATEUR Ed25519 key tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

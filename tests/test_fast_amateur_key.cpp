#include "datapump/fast/amateur_key.hpp"
#include <openssl/crypto.h>
#include <algorithm>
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

template<class F> void rejects(F&& action, const char* message, std::string_view reason = {}) {
    try { action(); }
    catch (const Error& error) {
        check(std::string_view(error.what()).find(reason) != std::string_view::npos,
              "unexpected Fast signing key error");
        return;
    }
    throw std::runtime_error(message);
}

struct Scratch {
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
        ("datapump-fast-amateur-key-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch() { std::filesystem::create_directory(dir); }
    ~Scratch() { std::error_code ignored; std::filesystem::remove_all(dir, ignored); }
};

struct PrivateBytes {
    Bytes bytes;
    ~PrivateBytes() { OPENSSL_cleanse(bytes.data(), bytes.size()); }
};

Bytes read(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    check(input.good(), "test output keyfile exists");
    return Bytes(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}
}

int main() {
    try {
        Scratch scratch;
        const auto signing_path = scratch.dir / "signing.key";
        const auto verification_path = scratch.dir / "signing.key.pub";
        const auto message = Bytes{0, 1, 2, 0xff, 'F', 'a', 's', 't'};

        const auto signing = AmateurKey::generate();
        const auto unrelated = AmateurKey::generate();
        check(signing.can_sign(), "generated key can sign");
        signing.save_pair(signing_path);
        const auto loaded_signing = AmateurKey::load(signing_path);
        const auto verifier = AmateurKey::load(verification_path);
        check(loaded_signing.can_sign(), "restored private signing key can sign");
        check(!verifier.can_sign(), "verification file contains no signing secret");
        check(signing.identity().size() == 32 && std::ranges::equal(signing.identity(), loaded_signing.identity()) &&
              std::ranges::equal(signing.identity(), verifier.identity()) &&
              !std::ranges::equal(signing.identity(), unrelated.identity()),
              "public bundle identity is canonical and key-specific");
#ifndef _WIN32
        using std::filesystem::perms;
        const auto owner_only = std::filesystem::status(signing_path).permissions();
        check((owner_only & (perms::group_all | perms::others_all)) == perms::none,
              "private signing material has owner-only permissions");
#endif

        constexpr std::array algorithms{SignatureAlgorithm::mac, SignatureAlgorithm::sqisign_i,
            SignatureAlgorithm::sqisign_v, SignatureAlgorithm::falcon_1024,
            SignatureAlgorithm::ml_dsa_44, SignatureAlgorithm::rsa_4096};
        for (const auto algorithm : algorithms) {
            const auto signature = loaded_signing.sign(algorithm, message);
            check(!signature.empty() && signature.size() <= signature_max_bytes(algorithm) &&
                  (algorithm == SignatureAlgorithm::falcon_1024 || signature.size() == signature_max_bytes(algorithm)),
                  "signature has its protocol width");
            check(signing.verify(algorithm, message, signature),
                  "the original private bundle verifies signatures from the restored private bundle");
            check(verifier.verify(algorithm, message, signature) == (algorithm != SignatureAlgorithm::mac),
                  "only asymmetric signatures verify using the .pub file");
            rejects([&] { (void)verifier.sign(algorithm, message); }, "verification key cannot sign");
            auto changed_message = message;
            changed_message.back() ^= 1;
            check(!loaded_signing.verify(algorithm, changed_message, signature), "modified message rejected");
            auto changed_signature = signature;
            changed_signature.front() ^= 1;
            check(!loaded_signing.verify(algorithm, message, changed_signature), "modified signature rejected");
            check(!loaded_signing.verify(algorithm, message, std::span(signature).first(signature.size() - 1)),
                  "truncated signature rejected");
            check(!unrelated.verify(algorithm, message, signature), "unrelated key rejected");
        }

        const auto encoded_public = read(verification_path);
        auto invalid = encoded_public;
        invalid.push_back(0);
        rejects([&] { (void)AmateurKey::decode(invalid); }, "keyfile trailing bytes are rejected");
        rejects([&] { (void)AmateurKey::decode(std::span(encoded_public).first(encoded_public.size() - 1)); },
                "truncated verification keyfile is rejected");
        invalid = encoded_public;
        invalid[8] = 19;
        rejects([&] { (void)AmateurKey::decode(invalid); }, "unknown kind is rejected");
        invalid = encoded_public;
        invalid[7] = '1';
        rejects([&] { (void)AmateurKey::decode(invalid); }, "retired Ed25519 format is rejected with guidance",
                "Generate a new Fast signing key pair");

        const PrivateBytes serialized{loaded_signing.encode_signing()};
        check(std::ranges::equal(AmateurKey::decode(serialized.bytes).identity(), verifier.identity()),
              "extended private keyfile consumers can load a bounded signing bundle");
        rejects([&] { (void)verifier.encode_signing(); }, "public bundle cannot export private encoding");
        PrivateBytes public_with_secrets{serialized.bytes};
        public_with_secrets.bytes[8] = 2;
        rejects([&] { (void)AmateurKey::decode(public_with_secrets.bytes); },
                "verification bundles cannot carry trailing secret material");

        rejects([&] { signing.save_pair(signing_path); }, "key pair save must refuse existing private file");
        const auto collision = scratch.dir / "collision.key";
        const auto collision_public = scratch.dir / "collision.key.pub";
        unrelated.save_verification(collision_public);
        const auto before = read(collision_public);
        rejects([&] { signing.save_pair(collision); }, "key pair save must refuse existing public companion");
        check(!std::filesystem::exists(collision) && read(collision_public) == before,
              "a failed pair write rolls back its private file and preserves the existing companion");

        const auto undone = scratch.dir / "undo.pub";
        rejects([&] {
            signing.save_verification(undone, [] { throw Error("Paired write failed in test"); });
        }, "paired-write failure is propagated");
        check(!std::filesystem::exists(undone), "own public file is rolled back after paired-write failure");

        const auto replaced = scratch.dir / "replaced.pub";
        const auto renamed = scratch.dir / "renamed.pub";
        rejects([&] {
            signing.save_verification(replaced, [&] {
                std::filesystem::rename(replaced, renamed);
                signing.save_verification(replaced);
                throw Error("Paired write failed after replacing path");
            });
        }, "paired-write failure is propagated when the public path changes");
        check(read(replaced) == encoded_public && read(renamed) == encoded_public,
              "rollback preserves a replacement with exactly the same verification keys");

        // Fixed verification widths in DPAMKEY2 are the pinned upstream
        // encodings. The final RSA field uses a bounded DER length prefix.
        constexpr std::array pq_public_widths{83U, 169U, 1793U, 1312U};
        constexpr auto mac_width = signature_max_bytes(SignatureAlgorithm::mac);
        constexpr std::size_t seed_width = 48;
        constexpr std::size_t seeded_algorithms = 3; // SQIsign-I, SQIsign-V, Falcon-1024
        constexpr std::size_t ml_dsa_private_width = 2560;
        const auto rsa_offset = encoded_public.size() + mac_width + seeded_algorithms * seed_width +
            ml_dsa_private_width;
        check(serialized.bytes.size() > rsa_offset + 2, "private bundle follows the seeded key layout");
        const auto rsa_width = 256U * serialized.bytes[rsa_offset] + serialized.bytes[rsa_offset + 1];
        check(serialized.bytes.size() == rsa_offset + 2 + rsa_width,
              "private bundles serialize seeds instead of expanded secret fields");

        const PrivateBytes unrelated_serialized{unrelated.encode_signing()};
        for (std::size_t i = 0; i < seeded_algorithms; ++i) {
            const auto seed_offset = encoded_public.size() + mac_width + i * seed_width;
            const auto unrelated_seed_offset = before.size() + mac_width + i * seed_width;
            PrivateBytes malformed{serialized.bytes};
            constexpr std::string_view invalid_pair = "post-quantum public and private keys do not match";
            // Corrupt only the seed. Both the advertised verification key and
            // the other independently generated secrets remain unchanged.
            malformed.bytes[seed_offset] ^= 1;
            rejects([&] { (void)AmateurKey::decode(malformed.bytes); },
                    "a damaged seed is rejected at import", invalid_pair);
            std::copy_n(unrelated_serialized.bytes.begin() + unrelated_seed_offset, seed_width,
                        malformed.bytes.begin() + seed_offset);
            rejects([&] { (void)AmateurKey::decode(malformed.bytes); },
                    "another valid seed cannot replace the original seed", invalid_pair);
            std::fill_n(malformed.bytes.begin() + seed_offset, seed_width, 0);
            rejects([&] { (void)AmateurKey::decode(malformed.bytes); },
                    "a zero seed is rejected at import", "all-zero key material");
        }
        std::size_t public_offset = 9;
        for (const auto width : pq_public_widths) {
            PrivateBytes swapped{serialized.bytes};
            std::copy_n(before.begin() + public_offset, width, swapped.bytes.begin() + public_offset);
            rejects([&] { (void)AmateurKey::decode(swapped.bytes); },
                    "a different post-quantum public key cannot be paired with the stored private key",
                    "post-quantum public and private keys do not match");
            public_offset += width;
        }
        PrivateBytes mismatched;
        mismatched.bytes.reserve(before.size() + serialized.bytes.size() - encoded_public.size());
        mismatched.bytes.insert(mismatched.bytes.end(), serialized.bytes.begin(),
                                serialized.bytes.begin() + public_offset);
        mismatched.bytes.insert(mismatched.bytes.end(), before.begin() + public_offset, before.end());
        mismatched.bytes.insert(mismatched.bytes.end(), serialized.bytes.begin() + encoded_public.size(),
                                serialized.bytes.end());
        rejects([&] { (void)AmateurKey::decode(mismatched.bytes); },
                "a different RSA public key cannot be paired with the stored private key",
                "RSA public and private keys do not match");

        std::cout << "Fast symmetric and asymmetric signing bundle tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

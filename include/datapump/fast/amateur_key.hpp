#pragma once

#include "datapump/types.hpp"
#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>

namespace datapump::fast {

enum class SignatureAlgorithm : std::uint8_t {
    mac = 0, sqisign_i, sqisign_v, falcon_1024, ml_dsa_44, rsa_4096
};

inline constexpr std::size_t signature_max_bytes(SignatureAlgorithm algorithm) noexcept {
    switch (algorithm) {
    case SignatureAlgorithm::mac: return 32;
    case SignatureAlgorithm::sqisign_i: return 200;
    case SignatureAlgorithm::sqisign_v: return 406;
    case SignatureAlgorithm::falcon_1024: return 1462;
    case SignatureAlgorithm::ml_dsa_44: return 2420;
    case SignatureAlgorithm::rsa_4096: return 512;
    }
    return 0;
}

// A Fast-specific signing bundle. Verification-only bundles contain only
// public keys. AMATEUR zeros itself supplies no authentication.
class AmateurKey final {
public:
    AmateurKey(const AmateurKey&) noexcept = default;
    AmateurKey& operator=(const AmateurKey&) noexcept = default;

    static AmateurKey generate();
    static AmateurKey load(const std::filesystem::path& path);
    static AmateurKey decode(std::span<const std::uint8_t> bytes);

    bool can_sign() const noexcept;
    std::span<const std::uint8_t> identity() const noexcept;
    // The caller owns and must cleanse the returned private encoding.
    Bytes encode_signing() const;
    void save_signing(const std::filesystem::path& path) const;
    // If the paired write fails, roll back this file only while its name
    // still identifies the object created by this call.
    void save_verification(const std::filesystem::path& path,
                           const std::function<void()>& paired_write = {}) const;
    void save_pair(const std::filesystem::path& path) const;
    Bytes sign(SignatureAlgorithm algorithm, std::span<const std::uint8_t> message) const;
    bool verify(SignatureAlgorithm algorithm, std::span<const std::uint8_t> message,
                std::span<const std::uint8_t> signature) const;

private:
    struct Impl;
    explicit AmateurKey(std::shared_ptr<const Impl> key) noexcept;
    std::shared_ptr<const Impl> key_;
};

}

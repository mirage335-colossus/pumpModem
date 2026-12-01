#pragma once

#include "datapump/types.hpp"
#include <filesystem>
#include <memory>
#include <span>

typedef struct evp_pkey_st EVP_PKEY;

namespace datapump::fast {

// A small Ed25519 signing identity or its verification-only public key.
// The AMATEUR zero key provides no authenticity. This credential does.
class AmateurKey final {
public:
    inline static constexpr std::size_t signature_bytes = 64;

    AmateurKey(const AmateurKey&) noexcept = default;
    AmateurKey& operator=(const AmateurKey&) noexcept = default;

    static AmateurKey generate();
    static AmateurKey load(const std::filesystem::path& path);

    bool can_sign() const noexcept;
    void save_signing(const std::filesystem::path& path) const;
    void save_verification(const std::filesystem::path& path) const;
    Bytes sign(std::span<const std::uint8_t> message) const;
    bool verify(std::span<const std::uint8_t> message,
                std::span<const std::uint8_t> signature) const;

private:
    AmateurKey(std::shared_ptr<EVP_PKEY> key, bool signing) noexcept;
    std::shared_ptr<EVP_PKEY> key_;
    bool signing_ = false;
};

}

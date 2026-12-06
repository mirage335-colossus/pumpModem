#pragma once

#include "datapump/crypto.hpp"
#include "datapump/fast/amateur_key.hpp"

namespace datapump::fast {

struct SigningKeyring {
    std::vector<KeyEntry> entries;
    std::optional<AmateurKey> signing_key;
};

SigningKeyring load_signing_keyring(const std::filesystem::path&,
    const std::optional<std::filesystem::path>& pad = {});
AmateurKey load_amateur_key(const std::filesystem::path&,
    const std::optional<std::filesystem::path>& pad = {});

[[nodiscard]] KeyfileGenerationResult create_signing_keyring(const std::filesystem::path&,
    const std::vector<std::string>& names, const std::optional<std::filesystem::path>& pad = {},
    const KeyfileGenerationOptions& generation = {});

}

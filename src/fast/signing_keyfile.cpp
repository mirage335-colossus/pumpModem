#include "datapump/fast/signing_keyfile.hpp"
#include <openssl/crypto.h>
#include <array>
#include <fstream>
#include <utility>

namespace datapump::fast {
namespace {
struct PrivateEncoding {
    Bytes bytes;
    ~PrivateEncoding() { OPENSSL_cleanse(bytes.data(), bytes.size()); }
};

bool is_confidential_keyring(const std::filesystem::path& path) {
    std::error_code error;
    if(!std::filesystem::is_regular_file(path,error))
        throw Error("Fast signing keyfile must be a readable regular file");
    std::ifstream input(path,std::ios::binary);
    std::array<char,8> header{};
    constexpr std::array<char,8> keyring_magic{'D','P','M','K','E','Y','0','4'};
    return input.read(header.data(),header.size())&&header==keyring_magic;
}

}

SigningKeyring load_signing_keyring(const std::filesystem::path& path,
                                  const std::optional<std::filesystem::path>& pad) {
    SigningKeyring result;
    result.entries=load_keyring(path,pad,[&](std::span<const std::uint8_t> extension) {
        auto key=AmateurKey::decode(extension);
        if(!key.can_sign())throw Error("Fast confidential keyfile requires a private signing bundle");
        result.signing_key=std::move(key);
    });
    return result;
}

AmateurKey load_amateur_key(const std::filesystem::path& path,
                           const std::optional<std::filesystem::path>& pad) {
    if(is_confidential_keyring(path)) {
        auto ring=load_signing_keyring(path,pad);
        if(!ring.signing_key)throw Error("This keyring has no Fast signing bundle. Generate a Fast keyfile for AMATEUR authentication");
        return std::move(*ring.signing_key);
    }
    if(pad)throw Error("An external pad requires a confidential Fast keyring");
    return AmateurKey::load(path);
}

KeyfileGenerationResult create_signing_keyring(const std::filesystem::path& path,
    const std::vector<std::string>& names, const std::optional<std::filesystem::path>& pad,
    const KeyfileGenerationOptions& generation) {
    if(generation.stop.stop_requested())throw Error("Fast keyfile generation cancelled");
    if(generation.progress)generation.progress("Generating independent Fast signing keys");
    const auto signing=AmateurKey::generate();
    if(generation.stop.stop_requested())throw Error("Fast keyfile generation cancelled");
    const PrivateEncoding encoded{signing.encode_signing()};
    auto verification_path=path;
    verification_path+=".pub";
    KeyfileGenerationResult result;
    signing.save_verification(verification_path,[&] {
        result=create_keyring(path,names,pad,generation,encoded.bytes);
    });
    return result;
}

}

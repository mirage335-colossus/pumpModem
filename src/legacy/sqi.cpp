#include "datapump/legacy/sqi.hpp"
#include "../signatures/sqisign_i.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdexcept>

namespace datapump::legacy::sqi {
Seed generate() {
    Seed seed{};
    if (RAND_priv_bytes_ex(nullptr,seed.data(),seed.size(),256)!=1) {
        erase(seed);
        throw std::runtime_error("Unable to generate a Legacy SQIsign seed");
    }
    return seed;
}
Public derive(const Seed& seed) {
    Public key{};
    if (datapump_sqisign_i_derive(key.data(),seed.data())!=0)
        throw std::runtime_error("Legacy SQIsign key generation failed");
    return key;
}
bool valid_public(const Public& key) { return datapump_sqisign_i_valid_public(key.data())!=0; }
Signature sign(const Seed& seed,std::string_view message) {
    Signature signature{};
    const auto* bytes=reinterpret_cast<const unsigned char*>(message.empty()?"":message.data());
    if (datapump_sqisign_i_sign(signature.data(),bytes,message.size(),seed.data())!=0)
        throw std::runtime_error("Legacy SQIsign signing failed");
    return signature;
}
bool verify(const Public& key,std::string_view message,const Signature& signature) {
    const auto* bytes=reinterpret_cast<const unsigned char*>(message.empty()?"":message.data());
    return datapump_sqisign_i_verify(signature.data(),bytes,message.size(),key.data())==0;
}
void erase(Seed& seed) noexcept { OPENSSL_cleanse(seed.data(),seed.size()); }
std::string fingerprint(const Public& key) {
    std::array<unsigned char,32> digest{};
    unsigned length=0;
    if (EVP_Digest(key.data(),key.size(),digest.data(),&length,EVP_sha256(),nullptr)!=1 || length!=digest.size())
        throw std::runtime_error("Unable to fingerprint Legacy SQIsign key");
    constexpr char hex[]="0123456789abcdef";
    std::string result;result.reserve(digest.size()*2);
    for (auto b:digest) {result+=hex[b>>4];result+=hex[b&15];}
    return result;
}
}

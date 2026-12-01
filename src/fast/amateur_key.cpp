#include "datapump/fast/amateur_key.hpp"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/bn.h>
#include <openssl/rand.h>
#include <array>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sddl.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace datapump::fast {
namespace {
constexpr std::array<std::uint8_t, 8> magic{'D','P','A','M','K','E','Y','1'};
constexpr std::uint8_t signing_kind = 1;
constexpr std::uint8_t verification_kind = 2;
constexpr std::size_t raw_key_bytes = 32;
constexpr std::size_t file_bytes = magic.size() + 1 + raw_key_bytes;

struct PkeyDeleter {
    void operator()(EVP_PKEY* key) const noexcept { EVP_PKEY_free(key); }
};
using Pkey = std::shared_ptr<EVP_PKEY>;
template<std::size_t Size>
struct WipedArray {
    std::array<std::uint8_t, Size> value{};
    WipedArray() = default;
    WipedArray(const WipedArray&) = delete;
    WipedArray& operator=(const WipedArray&) = delete;
    WipedArray(WipedArray&& other) noexcept : value(other.value) {
        OPENSSL_cleanse(other.value.data(), other.value.size());
    }
    WipedArray& operator=(WipedArray&& other) noexcept {
        if (this != &other) {
            OPENSSL_cleanse(value.data(), value.size());
            value = other.value;
            OPENSSL_cleanse(other.value.data(), other.value.size());
        }
        return *this;
    }
    ~WipedArray() { OPENSSL_cleanse(value.data(), value.size()); }
};

[[noreturn]] void key_error(const char* message) { throw Error(message); }

struct BnDeleter { void operator()(BIGNUM* value) const noexcept { BN_free(value); } };
using Bn = std::unique_ptr<BIGNUM, BnDeleter>;
struct BnContextDeleter { void operator()(BN_CTX* value) const noexcept { BN_CTX_free(value); } };
using BnContext = std::unique_ptr<BN_CTX, BnContextDeleter>;

struct Point {
    Bn x, y, z, t;
};

void require_bn(bool result) {
    if (!result) key_error("Fast AMATEUR public key validation failed");
}

Bn new_bn() {
    Bn value(BN_new());
    if (!value) key_error("Fast AMATEUR public key validation allocation failed");
    return value;
}

Bn from_decimal(const char* text) {
    BIGNUM* raw = nullptr;
    if (BN_dec2bn(&raw, text) == 0) key_error("Fast AMATEUR curve constant failed");
    return Bn(raw);
}

Bn prime() {
    Bn p = new_bn();
    require_bn(BN_one(p.get()) && BN_lshift(p.get(), p.get(), 255) &&
               BN_sub_word(p.get(), 19));
    return p;
}

Point identity() {
    Point result{new_bn(), new_bn(), new_bn(), new_bn()};
    require_bn(BN_set_word(result.x.get(), 0) && BN_one(result.y.get()) &&
               BN_one(result.z.get()) && BN_set_word(result.t.get(), 0));
    return result;
}

Point add_points(const Point& left, const Point& right, const BIGNUM* p,
                 const BIGNUM* d, BN_CTX* context) {
    BN_CTX_start(context);
    BIGNUM* a = BN_CTX_get(context); BIGNUM* b = BN_CTX_get(context);
    BIGNUM* c = BN_CTX_get(context); BIGNUM* e = BN_CTX_get(context);
    BIGNUM* f = BN_CTX_get(context); BIGNUM* g = BN_CTX_get(context);
    BIGNUM* h = BN_CTX_get(context); BIGNUM* temporary = BN_CTX_get(context);
    if (!temporary) { BN_CTX_end(context); key_error("Fast AMATEUR public key validation allocation failed"); }
    Point output{new_bn(), new_bn(), new_bn(), new_bn()};
    require_bn(BN_mod_sub(temporary, left.y.get(), left.x.get(), p, context) &&
        BN_mod_sub(a, right.y.get(), right.x.get(), p, context) &&
        BN_mod_mul(a, temporary, a, p, context) &&
        BN_mod_add(temporary, left.y.get(), left.x.get(), p, context) &&
        BN_mod_add(b, right.y.get(), right.x.get(), p, context) &&
        BN_mod_mul(b, temporary, b, p, context) &&
        BN_mod_mul(c, left.t.get(), right.t.get(), p, context) &&
        BN_mod_mul(c, c, d, p, context) && BN_mod_lshift1(c, c, p, context) &&
        BN_mod_mul(temporary, left.z.get(), right.z.get(), p, context) &&
        BN_mod_lshift1(temporary, temporary, p, context) &&
        BN_mod_sub(e, b, a, p, context) && BN_mod_sub(f, temporary, c, p, context) &&
        BN_mod_add(g, temporary, c, p, context) && BN_mod_add(h, b, a, p, context) &&
        BN_mod_mul(output.x.get(), e, f, p, context) &&
        BN_mod_mul(output.y.get(), g, h, p, context) &&
        BN_mod_mul(output.t.get(), e, h, p, context) &&
        BN_mod_mul(output.z.get(), f, g, p, context));
    BN_CTX_end(context);
    return output;
}

Point multiply(const Point& point, const BIGNUM* scalar, const BIGNUM* p,
               const BIGNUM* d, BN_CTX* context) {
    Point result = identity();
    for (int bit = BN_num_bits(scalar) - 1; bit >= 0; --bit) {
        result = add_points(result, result, p, d, context);
        if (BN_is_bit_set(scalar, bit)) result = add_points(result, point, p, d, context);
    }
    return result;
}

bool is_identity(const Point& point) {
    return BN_is_zero(point.x.get()) && BN_cmp(point.y.get(), point.z.get()) == 0;
}

// RFC 8032 section 5.1.3 decodes x as +/-sqrt((y^2-1)/(d*y^2+1)). Requiring
// canonical encodings and [L]A=identity, then rejecting the identity, admits
// exactly the nonidentity prime-order subgroup and excludes mixed-order keys.
void validate_ed25519_public(std::span<const std::uint8_t, raw_key_bytes> encoded) {
    BnContext context(BN_CTX_new());
    if (!context) key_error("Fast AMATEUR public key validation allocation failed");
    Bn p = prime();
    Bn y = new_bn();
    std::array<std::uint8_t, raw_key_bytes> y_bytes{};
    std::copy(encoded.begin(), encoded.end(), y_bytes.begin());
    const bool x_odd = (y_bytes.back() & 0x80U) != 0;
    y_bytes.back() &= 0x7fU;
    require_bn(BN_lebin2bn(y_bytes.data(), y_bytes.size(), y.get()) != nullptr);
    OPENSSL_cleanse(y_bytes.data(), y_bytes.size());
    if (BN_cmp(y.get(), p.get()) >= 0) key_error("Noncanonical Fast AMATEUR public key encoding");

    BN_CTX_start(context.get());
    BIGNUM* y2 = BN_CTX_get(context.get()); BIGNUM* numerator = BN_CTX_get(context.get());
    BIGNUM* denominator = BN_CTX_get(context.get()); BIGNUM* inverse = BN_CTX_get(context.get());
    BIGNUM* x2 = BN_CTX_get(context.get());
    BIGNUM* temporary = BN_CTX_get(context.get());
    if (!temporary) { BN_CTX_end(context.get()); key_error("Fast AMATEUR public key validation allocation failed"); }
    Bn x = new_bn();
    Bn d = new_bn();
    require_bn(BN_mod_sqr(y2, y.get(), p.get(), context.get()) &&
               BN_mod_sub(numerator, y2, BN_value_one(), p.get(), context.get()));
    Bn d_numerator = from_decimal("121665"); Bn d_denominator = from_decimal("121666");
    require_bn(BN_mod_sub(d_numerator.get(), p.get(), d_numerator.get(), p.get(), context.get()) &&
               BN_mod_inverse(inverse, d_denominator.get(), p.get(), context.get()) &&
               BN_mod_mul(d.get(), d_numerator.get(), inverse, p.get(), context.get()) &&
               BN_mod_mul(temporary, d.get(), y2, p.get(), context.get()) &&
               BN_mod_add(denominator, temporary, BN_value_one(), p.get(), context.get()) &&
               BN_mod_inverse(inverse, denominator, p.get(), context.get()) &&
               BN_mod_mul(x2, numerator, inverse, p.get(), context.get()));
    BIGNUM* root = BN_mod_sqrt(x.get(), x2, p.get(), context.get());
    if (!root) { BN_CTX_end(context.get()); key_error("Fast AMATEUR public key is not a curve point"); }
    const bool actual_odd = BN_is_odd(x.get());
    if (BN_is_zero(x.get()) && x_odd) {
        BN_CTX_end(context.get()); key_error("Noncanonical Fast AMATEUR public key sign bit");
    }
    if (actual_odd != x_odd) require_bn(BN_sub(x.get(), p.get(), x.get()));
    BN_CTX_end(context.get());

    Point point{new_bn(), new_bn(), new_bn(), new_bn()};
    require_bn(BN_copy(point.x.get(), x.get()) && BN_copy(point.y.get(), y.get()) &&
               BN_one(point.z.get()) && BN_mod_mul(point.t.get(), point.x.get(), point.y.get(), p.get(), context.get()));
    Bn order = from_decimal("7237005577332262213973186563042994240857116359379907606001950938285454250989");
    const auto prime_order = multiply(point, order.get(), p.get(), d.get(), context.get());
    if (!is_identity(prime_order) || is_identity(point))
        key_error("Fast AMATEUR public key must be a nonzero prime-subgroup point");
}

Pkey private_key(std::span<const std::uint8_t, raw_key_bytes> seed) {
    EVP_PKEY* raw = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr,
                                                  seed.data(), seed.size());
    if (!raw) key_error("Cannot construct Fast AMATEUR signing key");
    return Pkey(raw, PkeyDeleter{});
}

Pkey public_key(std::span<const std::uint8_t, raw_key_bytes> bytes) {
    validate_ed25519_public(bytes);
    EVP_PKEY* raw = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr,
                                                 bytes.data(), bytes.size());
    if (!raw) key_error("Cannot construct Fast AMATEUR verification key");
    return Pkey(raw, PkeyDeleter{});
}

WipedArray<file_bytes> encode(std::uint8_t kind,
                              std::span<const std::uint8_t, raw_key_bytes> key) {
    WipedArray<file_bytes> bytes;
    std::copy(magic.begin(), magic.end(), bytes.value.begin());
    bytes.value[magic.size()] = kind;
    std::copy(key.begin(), key.end(), bytes.value.begin() + magic.size() + 1);
    return bytes;
}

void write_exclusive(const std::filesystem::path& path,
                     std::span<const std::uint8_t> bytes, bool private_file) {
#ifdef _WIN32
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, FALSE};
    if (private_file) {
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                L"D:P(A;;FA;;;OW)", SDDL_REVISION_1, &descriptor, nullptr))
            key_error("Cannot construct owner-only Fast AMATEUR key permissions");
        attributes.lpSecurityDescriptor = descriptor;
    }
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0,
        private_file ? &attributes : nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (descriptor) LocalFree(descriptor);
    if (handle == INVALID_HANDLE_VALUE)
        key_error("Cannot exclusively create Fast AMATEUR keyfile");
    int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_BINARY | _O_WRONLY);
    if (fd < 0) {
        CloseHandle(handle);
        DeleteFileW(path.c_str());
        key_error("Cannot open Fast AMATEUR keyfile output");
    }
    std::FILE* file = _fdopen(fd, "wb");
    if (!file) {
        _close(fd);
        DeleteFileW(path.c_str());
        key_error("Cannot open Fast AMATEUR keyfile output");
    }
#else
    const int mode = private_file ? 0600 : 0644;
    const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, mode);
    if (fd < 0) key_error("Cannot exclusively create Fast AMATEUR keyfile");
    std::FILE* file = fdopen(fd, "wb");
    if (!file) {
        close(fd);
        unlink(path.c_str());
        key_error("Cannot open Fast AMATEUR keyfile output");
    }
#endif
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
    ok = ok && std::fflush(file) == 0;
    ok = std::fclose(file) == 0 && ok;
    if (!ok) {
#ifdef _WIN32
        DeleteFileW(path.c_str());
#else
        unlink(path.c_str());
#endif
        key_error("Cannot write Fast AMATEUR keyfile");
    }
}

WipedArray<file_bytes + 1> read_keyfile(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) key_error("Cannot open Fast AMATEUR keyfile");
    WipedArray<file_bytes + 1> bytes;
    input.read(reinterpret_cast<char*>(bytes.value.data()), bytes.value.size());
    const auto count = input.gcount();
    if (count != static_cast<std::streamsize>(file_bytes) || !input.eof())
        key_error("Invalid Fast AMATEUR keyfile extent");
    return bytes;
}
}

AmateurKey::AmateurKey(std::shared_ptr<EVP_PKEY> key, bool signing) noexcept
    : key_(std::move(key)), signing_(signing) {}

AmateurKey AmateurKey::generate() {
    WipedArray<raw_key_bytes> seed;
    if (RAND_bytes(seed.value.data(), static_cast<int>(seed.value.size())) != 1)
        key_error("Fast AMATEUR signing key randomness unavailable");
    Pkey key;
    key = private_key(seed.value);
    return AmateurKey(std::move(key), true);
}

AmateurKey AmateurKey::load(const std::filesystem::path& path) {
    auto bytes = read_keyfile(path);
    if (!std::equal(magic.begin(), magic.end(), bytes.value.begin()))
        key_error("Unrecognized Fast AMATEUR keyfile");
    const auto kind = bytes.value[magic.size()];
    const auto raw = std::span<const std::uint8_t, raw_key_bytes>(bytes.value.data() + magic.size() + 1,
                                                                  raw_key_bytes);
    Pkey key;
    if (kind == signing_kind) key = private_key(raw);
    else if (kind == verification_kind) key = public_key(raw);
    else key_error("Unknown Fast AMATEUR keyfile type");
    return AmateurKey(std::move(key), kind == signing_kind);
}

bool AmateurKey::can_sign() const noexcept { return signing_; }

void AmateurKey::save_signing(const std::filesystem::path& path) const {
    if (!signing_) key_error("Fast AMATEUR verification key cannot be saved as signing material");
    WipedArray<raw_key_bytes> seed;
    std::size_t size = seed.value.size();
    if (EVP_PKEY_get_raw_private_key(key_.get(), seed.value.data(), &size) != 1 || size != seed.value.size())
        key_error("Cannot export Fast AMATEUR signing key");
    auto bytes = encode(signing_kind, seed.value);
    write_exclusive(path, bytes.value, true);
}

void AmateurKey::save_verification(const std::filesystem::path& path) const {
    WipedArray<raw_key_bytes> raw;
    std::size_t size = raw.value.size();
    if (EVP_PKEY_get_raw_public_key(key_.get(), raw.value.data(), &size) != 1 || size != raw.value.size())
        key_error("Cannot export Fast AMATEUR verification key");
    auto bytes = encode(verification_kind, raw.value);
    write_exclusive(path, bytes.value, false);
}

Bytes AmateurKey::sign(std::span<const std::uint8_t> message) const {
    if (!signing_) key_error("Fast AMATEUR verification key cannot sign");
    EVP_MD_CTX* context = EVP_MD_CTX_new();
    if (!context) key_error("Cannot allocate Fast AMATEUR signature state");
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> holder(context, EVP_MD_CTX_free);
    if (EVP_DigestSignInit(context, nullptr, nullptr, nullptr, key_.get()) != 1)
        key_error("Cannot initialize Fast AMATEUR signature");
    Bytes signature(signature_bytes);
    std::size_t size = signature.size();
    if (EVP_DigestSign(context, signature.data(), &size, message.data(), message.size()) != 1 ||
        size != signature_bytes)
        key_error("Fast AMATEUR signing failed");
    return signature;
}

bool AmateurKey::verify(std::span<const std::uint8_t> message,
                        std::span<const std::uint8_t> signature) const {
    if (signature.size() != signature_bytes) return false;
    EVP_MD_CTX* context = EVP_MD_CTX_new();
    if (!context) key_error("Cannot allocate Fast AMATEUR verification state");
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> holder(context, EVP_MD_CTX_free);
    if (EVP_DigestVerifyInit(context, nullptr, nullptr, nullptr, key_.get()) != 1)
        key_error("Cannot initialize Fast AMATEUR verification");
    const int result = EVP_DigestVerify(context, signature.data(), signature.size(),
                                        message.data(), message.size());
    if (result < 0) key_error("Fast AMATEUR verification failed internally");
    return result == 1;
}
}

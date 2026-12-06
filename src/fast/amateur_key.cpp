#include "datapump/fast/amateur_key.hpp"
#include "signature_backend.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <fstream>
#include <utility>

#ifdef _WIN32
#include <sddl.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace datapump::fast {
namespace {
constexpr std::array<std::uint8_t, 8> magic{'D','P','A','M','K','E','Y','2'};
constexpr std::array<std::uint8_t, 8> old_magic{'D','P','A','M','K','E','Y','1'};
constexpr std::uint8_t signing_kind = 1;
constexpr std::uint8_t verification_kind = 2;
constexpr std::size_t keyfile_limit = 16 * 1024;
constexpr std::size_t rsa_public_limit = 1024;
constexpr std::size_t rsa_private_limit = 4096;
constexpr int rsa_bits = 4096;
constexpr std::size_t mac_bytes = signature_max_bytes(SignatureAlgorithm::mac);
constexpr std::array pq_algorithms{
    SignatureAlgorithm::sqisign_i, SignatureAlgorithm::sqisign_v,
    SignatureAlgorithm::falcon_1024, SignatureAlgorithm::ml_dsa_44,
};
constexpr std::uint8_t empty_message = 0;

using Pkey = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using PkeyContext = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;
using Digest = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;

struct SecretBytes {
    Bytes bytes;
    SecretBytes() = default;
    explicit SecretBytes(Bytes input) : bytes(std::move(input)) {}
    SecretBytes(const SecretBytes&) = delete;
    SecretBytes& operator=(const SecretBytes&) = delete;
    ~SecretBytes() { OPENSSL_cleanse(bytes.data(), bytes.size()); }
};

struct PqKey {
    Bytes verification;
    SecretBytes signing;
    SecretBytes seed;
};

[[noreturn]] void key_error(const char* message) { throw Error(message); }

datapump_fast_signature_id backend_id(SignatureAlgorithm algorithm) {
    switch (algorithm) {
    case SignatureAlgorithm::sqisign_i: return DATAPUMP_FAST_SQISIGN_I;
    case SignatureAlgorithm::sqisign_v: return DATAPUMP_FAST_SQISIGN_V;
    case SignatureAlgorithm::falcon_1024: return DATAPUMP_FAST_FALCON_1024;
    case SignatureAlgorithm::ml_dsa_44: return DATAPUMP_FAST_ML_DSA_44;
    default: key_error("Invalid Fast post-quantum signature algorithm");
    }
}

datapump_fast_signature_sizes backend_sizes(SignatureAlgorithm algorithm) {
    datapump_fast_signature_sizes sizes{};
    if (datapump_fast_signature_get_sizes(backend_id(algorithm), &sizes) != 1 ||
        !sizes.public_key || !sizes.private_key || sizes.signature != signature_max_bytes(algorithm))
        key_error("Fast post-quantum signature backend is unavailable or has incompatible dimensions");
    return sizes;
}

std::span<const std::uint8_t> take(std::span<const std::uint8_t>& bytes, std::size_t count) {
    if (count > bytes.size()) key_error("Invalid Fast signing keyfile extent");
    const auto next = bytes.first(count);
    bytes = bytes.subspan(count);
    return next;
}

std::span<const std::uint8_t> take_der(std::span<const std::uint8_t>& bytes, std::size_t limit) {
    const auto length = take(bytes, 2);
    const auto count = 256U * length[0] + length[1];
    if (!count || count > limit) key_error("Invalid Fast RSA key extent");
    return take(bytes, count);
}

void append(Bytes& out, std::span<const std::uint8_t> bytes) {
    out.insert(out.end(), bytes.begin(), bytes.end());
}

void append_der(Bytes& out, std::span<const std::uint8_t> bytes) {
    out.push_back(static_cast<std::uint8_t>(bytes.size() >> 8));
    out.push_back(static_cast<std::uint8_t>(bytes.size()));
    append(out, bytes);
}

void import_raw(Bytes& dest, std::span<const std::uint8_t> bytes) {
    if (std::ranges::all_of(bytes, [](auto value) { return value == 0; }))
        key_error("Fast signing keyfile contains all-zero key material");
    dest.assign(bytes.begin(), bytes.end());
}

Pkey generate_rsa() {
    PkeyContext context(EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr), EVP_PKEY_CTX_free);
    EVP_PKEY* generated = nullptr;
    if (!context || EVP_PKEY_keygen_init(context.get()) != 1 ||
        EVP_PKEY_CTX_set_rsa_keygen_bits(context.get(), rsa_bits) != 1)
        key_error("Cannot initialize Fast RSA-4096 key generation");
    const auto result = EVP_PKEY_keygen(context.get(), &generated);
    Pkey key(generated, EVP_PKEY_free);
    if (result != 1 || !key) key_error("Fast RSA-4096 key generation failed");
    return key;
}

Bytes rsa_verification_der(const EVP_PKEY* key) {
    const auto length = i2d_PUBKEY(key, nullptr);
    if (length <= 0 || static_cast<std::size_t>(length) > rsa_public_limit)
        key_error("Cannot encode Fast RSA verification key");
    Bytes bytes(static_cast<std::size_t>(length));
    auto cursor = bytes.data();
    if (i2d_PUBKEY(key, &cursor) != length) key_error("Cannot encode Fast RSA verification key");
    return bytes;
}

void rsa_signing_der(const EVP_PKEY* key, SecretBytes& out) {
    const auto length = i2d_PrivateKey(key, nullptr);
    if (length <= 0 || static_cast<std::size_t>(length) > rsa_private_limit)
        key_error("Cannot encode Fast RSA signing key");
    out.bytes.resize(static_cast<std::size_t>(length));
    auto cursor = out.bytes.data();
    if (i2d_PrivateKey(key, &cursor) != length) key_error("Cannot encode Fast RSA signing key");
}

void validate_rsa(EVP_PKEY* key, bool signing) {
    if (!key || EVP_PKEY_base_id(key) != EVP_PKEY_RSA || EVP_PKEY_get_bits(key) != rsa_bits)
        key_error("Fast signing keyfile requires RSA-4096");
    PkeyContext context(EVP_PKEY_CTX_new(key, nullptr), EVP_PKEY_CTX_free);
    if (!context || EVP_PKEY_public_check(context.get()) != 1 ||
        (signing && EVP_PKEY_pairwise_check(context.get()) != 1))
        key_error("Fast signing keyfile has invalid RSA key material");
}

Pkey import_rsa(std::span<const std::uint8_t> encoded, bool signing) {
    auto cursor = encoded.data();
    const auto length = static_cast<long>(encoded.size());
    Pkey result(signing ? d2i_PrivateKey(EVP_PKEY_RSA, nullptr, &cursor, length) :
                         d2i_PUBKEY(nullptr, &cursor, length), EVP_PKEY_free);
    if (cursor != encoded.data() + length) key_error("Invalid Fast RSA key encoding");
    validate_rsa(result.get(), signing);
    if (signing) {
        SecretBytes canonical;
        rsa_signing_der(result.get(), canonical);
        if (canonical.bytes.size() != encoded.size() ||
            CRYPTO_memcmp(canonical.bytes.data(), encoded.data(), encoded.size()) != 0)
            key_error("Noncanonical Fast RSA signing key");
    } else if (!std::ranges::equal(rsa_verification_der(result.get()), encoded)) {
        key_error("Noncanonical Fast RSA verification key");
    }
    return result;
}

void group_mac(std::span<const std::uint8_t> secret, std::span<const std::uint8_t> message,
               std::span<std::uint8_t, mac_bytes> out) {
    std::size_t size = 0;
    auto* result = EVP_Q_mac(nullptr, "HMAC", nullptr, "SHA256", nullptr, secret.data(), secret.size(),
        message.data(), message.size(), out.data(), out.size(), &size);
    if (!result || size != out.size()) key_error("Fast symmetric authentication failed");
}

void set_pss_parameters(EVP_PKEY_CTX* context) {
    if (EVP_PKEY_CTX_set_rsa_padding(context, RSA_PKCS1_PSS_PADDING) != 1 ||
        EVP_PKEY_CTX_set_rsa_mgf1_md(context, EVP_sha256()) != 1 ||
        EVP_PKEY_CTX_set_rsa_pss_saltlen(context, 32) != 1)
        key_error("Cannot initialize Fast RSA-PSS parameters");
}

// Identify the opened object before writing or invoking paired-file callbacks.
// A failure must not remove a different file subsequently installed at path_.
class KeyfileRollback {
public:
    explicit KeyfileRollback(const std::filesystem::path& path) noexcept : path_(path) {}
    KeyfileRollback(const KeyfileRollback&) = delete;
    KeyfileRollback& operator=(const KeyfileRollback&) = delete;
#ifdef _WIN32
    bool arm(HANDLE handle) noexcept {
        armed_ = GetFileInformationByHandle(handle, &created_) != 0;
        return armed_ && DuplicateHandle(GetCurrentProcess(), handle, GetCurrentProcess(),
            &opened_, 0, FALSE, DUPLICATE_SAME_ACCESS) != 0;
    }
#else
    bool arm(int fd) noexcept {
        armed_ = fstat(fd, &created_) == 0;
        if (!armed_) return false;
#ifdef __EMSCRIPTEN__
        opened_ = dup(fd);
#else
        opened_ = fcntl(fd, F_DUPFD_CLOEXEC, 0);
#endif
        return opened_ >= 0;
    }
#endif
    void commit() noexcept { armed_ = false; }
    bool remove_owned() noexcept {
        if (!std::exchange(armed_, false)) return true;
#ifdef _WIN32
        const auto handle = CreateFileW(path_.c_str(), DELETE | FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
            FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            const auto error = GetLastError();
            return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
        }
        BY_HANDLE_FILE_INFORMATION current{};
        bool removed = GetFileInformationByHandle(handle, &current) != 0;
        if (removed && current.dwVolumeSerialNumber == created_.dwVolumeSerialNumber &&
            current.nFileIndexHigh == created_.nFileIndexHigh &&
            current.nFileIndexLow == created_.nFileIndexLow) {
            FILE_DISPOSITION_INFO disposition{TRUE};
            removed = SetFileInformationByHandle(handle, FileDispositionInfo, &disposition,
                                                  sizeof(disposition)) != 0;
        }
        CloseHandle(handle);
        return removed;
#else
        struct stat current{};
        if (lstat(path_.c_str(), &current) != 0) return errno == ENOENT || errno == ENOTDIR;
        if (current.st_dev != created_.st_dev || current.st_ino != created_.st_ino) return true;
        return unlink(path_.c_str()) == 0 || errno == ENOENT;
#endif
    }
    ~KeyfileRollback() {
        (void)remove_owned();
#ifdef _WIN32
        if (opened_ != INVALID_HANDLE_VALUE) CloseHandle(opened_);
#else
        if (opened_ >= 0) close(opened_);
#endif
    }

private:
    const std::filesystem::path& path_;
    // Retain the original handle until commit or rollback, so deletion and
    // replacement at the pathname cannot recycle the recorded identity.
#ifdef _WIN32
    HANDLE opened_ = INVALID_HANDLE_VALUE;
    BY_HANDLE_FILE_INFORMATION created_{};
#else
    int opened_ = -1;
    struct stat created_{};
#endif
    bool armed_ = false;
};

void write_exclusive(const std::filesystem::path& path,
                     std::span<const std::uint8_t> bytes, bool private_file,
                     KeyfileRollback& rollback) {
#ifdef _WIN32
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, FALSE};
    if (private_file) {
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                L"D:P(A;;FA;;;OW)", SDDL_REVISION_1, &descriptor, nullptr))
            key_error("Cannot construct owner-only Fast signing key permissions");
        attributes.lpSecurityDescriptor = descriptor;
    }
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        private_file ? &attributes : nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (descriptor) LocalFree(descriptor);
    if (handle == INVALID_HANDLE_VALUE) key_error("Cannot exclusively create Fast signing keyfile");
    const auto transfer = [&] {
        while (!bytes.empty()) {
            DWORD count = 0;
            if (!WriteFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr) || !count)
                return false;
            bytes = bytes.subspan(count);
        }
        return FlushFileBuffers(handle) != 0;
    };
    const bool owned = rollback.arm(handle);
    const bool written = owned && transfer();
    const bool closed = CloseHandle(handle) != 0;
#else
    const int mode = private_file ? 0600 : 0644;
    const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, mode);
    if (fd < 0) key_error("Cannot exclusively create Fast signing keyfile");
    const auto transfer = [&] {
        while (!bytes.empty()) {
            const auto count = write(fd, bytes.data(), bytes.size());
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) return false;
            bytes = bytes.subspan(static_cast<std::size_t>(count));
        }
        return fsync(fd) == 0;
    };
    const bool owned = rollback.arm(fd);
    const bool written = owned && transfer();
    const bool closed = close(fd) == 0;
#endif
    if (!owned) key_error("Cannot retain the newly created Fast signing keyfile identity");
    if (!written || !closed) key_error("Cannot write Fast signing keyfile");
}
}

struct AmateurKey::Impl {
    SecretBytes mac;
    std::array<PqKey, pq_algorithms.size()> pq;
    Pkey rsa{nullptr, EVP_PKEY_free};
    Bytes verification_file;
    std::array<std::uint8_t, 32> fingerprint{};

    void prepare_verification_file() {
        verification_file.insert(verification_file.end(), magic.begin(), magic.end());
        verification_file.push_back(verification_kind);
        for (const auto& key : pq) append(verification_file, key.verification);
        append_der(verification_file, rsa_verification_der(rsa.get()));
        std::size_t length = 0;
        if (EVP_Q_digest(nullptr, "SHA256", nullptr, verification_file.data(), verification_file.size(),
                         fingerprint.data(), &length) != 1 || length != fingerprint.size())
            key_error("Cannot compute Fast signing key identity");
    }
};

AmateurKey::AmateurKey(std::shared_ptr<const Impl> key) noexcept : key_(std::move(key)) {}

AmateurKey AmateurKey::generate() {
    auto material = std::make_shared<Impl>();
    material->mac.bytes.resize(mac_bytes);
    if (RAND_priv_bytes(material->mac.bytes.data(), static_cast<int>(mac_bytes)) != 1)
        key_error("Fast signing key randomness unavailable");
    for (std::size_t i = 0; i < pq_algorithms.size(); ++i) {
        const auto algorithm = pq_algorithms[i];
        const auto sizes = backend_sizes(algorithm);
        auto& key = material->pq[i];
        key.verification.resize(sizes.public_key);
        key.signing.bytes.resize(sizes.private_key);
        if (sizes.private_key_seed) {
            key.seed.bytes.resize(sizes.private_key_seed);
            if (RAND_priv_bytes(key.seed.bytes.data(), static_cast<int>(key.seed.bytes.size())) != 1 ||
                datapump_fast_signature_keypair_from_seed(backend_id(algorithm), key.verification.data(),
                    key.signing.bytes.data(), key.seed.bytes.data()) != 1)
                key_error("Fast seeded post-quantum key generation failed");
        } else if (datapump_fast_signature_keypair(backend_id(algorithm), key.verification.data(),
                                                   key.signing.bytes.data()) != 1) {
            key_error("Fast post-quantum key generation failed");
        }
    }
    material->rsa = generate_rsa();
    material->prepare_verification_file();
    return AmateurKey(std::move(material));
}

AmateurKey AmateurKey::load(const std::filesystem::path& path) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error))
        key_error("Fast signing keyfile must be a regular file");
    std::ifstream input;
    input.rdbuf()->pubsetbuf(nullptr, 0);
    input.open(path, std::ios::binary);
    if (!input) key_error("Cannot open Fast signing keyfile");
    SecretBytes encoded{Bytes(keyfile_limit + 1)};
    input.read(reinterpret_cast<char*>(encoded.bytes.data()), encoded.bytes.size());
    if (!input.eof() || input.bad()) key_error("Invalid Fast signing keyfile extent");
    return decode(std::span(encoded.bytes).first(static_cast<std::size_t>(input.gcount())));
}

AmateurKey AmateurKey::decode(std::span<const std::uint8_t> bytes) {
    if (bytes.size() > keyfile_limit) key_error("Invalid Fast signing keyfile extent");
    const auto header = take(bytes, magic.size());
    if (std::ranges::equal(header, old_magic))
        key_error("Retired Fast Ed25519 keyfile. Generate a new Fast signing key pair");
    if (!std::ranges::equal(header, magic)) key_error("Unrecognized Fast signing keyfile");
    const auto kind = take(bytes, 1).front();
    if (kind != signing_kind && kind != verification_kind) key_error("Unknown Fast signing keyfile type");

    auto material = std::make_shared<Impl>();
    for (std::size_t i = 0; i < pq_algorithms.size(); ++i) {
        const auto sizes = backend_sizes(pq_algorithms[i]);
        import_raw(material->pq[i].verification, take(bytes, sizes.public_key));
    }
    const auto rsa_public = take_der(bytes, rsa_public_limit);
    material->rsa = import_rsa(rsa_public, false);
    if (kind == signing_kind) {
        import_raw(material->mac.bytes, take(bytes, mac_bytes));
        for (std::size_t i = 0; i < pq_algorithms.size(); ++i) {
            const auto algorithm = pq_algorithms[i];
            const auto sizes = backend_sizes(algorithm);
            auto& key = material->pq[i];
            constexpr auto invalid_pair = "Fast post-quantum public and private keys do not match or are invalid";
            if (sizes.private_key_seed) {
                // Rebuild the signing state through the upstream key generator.
                // The keyfile never supplies internal arithmetic state to the signer.
                import_raw(key.seed.bytes, take(bytes, sizes.private_key_seed));
                key.signing.bytes.resize(sizes.private_key);
                Bytes verification(sizes.public_key);
                if (datapump_fast_signature_keypair_from_seed(backend_id(algorithm), verification.data(),
                        key.signing.bytes.data(), key.seed.bytes.data()) != 1 ||
                    CRYPTO_memcmp(verification.data(), key.verification.data(), verification.size()) != 0)
                    key_error(invalid_pair);
            } else {
                import_raw(key.signing.bytes, take(bytes, sizes.private_key));
                if (datapump_fast_signature_keypair_matches(backend_id(algorithm), key.verification.data(),
                                                           key.signing.bytes.data()) != 1)
                    key_error(invalid_pair);
            }
        }
        auto rsa_private = import_rsa(take_der(bytes, rsa_private_limit), true);
        if (EVP_PKEY_eq(material->rsa.get(), rsa_private.get()) != 1)
            key_error("Fast RSA public and private keys do not match");
        material->rsa = std::move(rsa_private);
    }
    if (!bytes.empty()) key_error("Invalid Fast signing keyfile extent");
    material->prepare_verification_file();
    return AmateurKey(std::move(material));
}

bool AmateurKey::can_sign() const noexcept { return !key_->mac.bytes.empty(); }

std::span<const std::uint8_t> AmateurKey::identity() const noexcept { return key_->fingerprint; }

Bytes AmateurKey::encode_signing() const {
    if (!can_sign()) key_error("Fast verification keyfile contains no signing material");
    SecretBytes private_rsa;
    rsa_signing_der(key_->rsa.get(), private_rsa);
    SecretBytes output;
    output.bytes.reserve(keyfile_limit);
    append(output.bytes, key_->verification_file);
    output.bytes[magic.size()] = signing_kind;
    append(output.bytes, key_->mac.bytes);
    for (const auto& key : key_->pq) append(output.bytes, key.seed.bytes.empty() ? key.signing.bytes : key.seed.bytes);
    append_der(output.bytes, private_rsa.bytes);
    if (output.bytes.size() > keyfile_limit) key_error("Fast signing keyfile exceeds its size limit");
    return std::move(output.bytes);
}

void AmateurKey::save_signing(const std::filesystem::path& path) const {
    const SecretBytes output(encode_signing());
    KeyfileRollback rollback(path);
    write_exclusive(path, output.bytes, true, rollback);
    rollback.commit();
}

void AmateurKey::save_verification(const std::filesystem::path& path,
                                  const std::function<void()>& paired_write) const {
    KeyfileRollback rollback(path);
    write_exclusive(path, key_->verification_file, false, rollback);
    try {
        if (paired_write) paired_write();
    } catch (...) {
        if (!rollback.remove_owned())
            key_error("Fast paired write failed and the new verification file could not be removed");
        throw;
    }
    rollback.commit();
}

void AmateurKey::save_pair(const std::filesystem::path& path) const {
    auto verification_path = path;
    verification_path += ".pub";
    const SecretBytes output(encode_signing());
    KeyfileRollback rollback(path);
    write_exclusive(path, output.bytes, true, rollback);
    try {
        save_verification(verification_path);
    } catch (...) {
        if (!rollback.remove_owned())
            key_error("Could not write the Fast .pub file or roll back the newly created signing keyfile");
        throw;
    }
    rollback.commit();
}

Bytes AmateurKey::sign(SignatureAlgorithm algorithm, std::span<const std::uint8_t> message) const {
    if (!can_sign()) key_error("Fast verification keyfile cannot sign");
    const auto limit = signature_max_bytes(algorithm);
    if (!limit) key_error("Unknown Fast signature algorithm");
    Bytes signature(limit);
    if (algorithm == SignatureAlgorithm::mac) {
        group_mac(key_->mac.bytes, message, std::span<std::uint8_t, mac_bytes>(signature));
        return signature;
    }
    std::size_t length = limit;
    if (algorithm == SignatureAlgorithm::rsa_4096) {
        Digest context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        EVP_PKEY_CTX* parameters = nullptr;
        if (!context || EVP_DigestSignInit(context.get(), &parameters, EVP_sha256(), nullptr, key_->rsa.get()) != 1)
            key_error("Cannot initialize Fast RSA-PSS signature");
        set_pss_parameters(parameters);
        if (EVP_DigestSign(context.get(), signature.data(), &length, message.data(), message.size()) != 1)
            key_error("Fast RSA-PSS signing failed");
    } else {
        const auto slot = static_cast<std::size_t>(algorithm) - 1;
        const auto* input = message.empty() ? &empty_message : message.data();
        if (datapump_fast_signature_sign(backend_id(algorithm), signature.data(), &length,
                input, message.size(), key_->pq[slot].signing.bytes.data()) != 1)
            key_error("Fast post-quantum signing failed");
    }
    if (!length || length > limit || (algorithm != SignatureAlgorithm::falcon_1024 && length != limit))
        key_error("Fast signature backend returned an invalid signature width");
    signature.resize(length);
    return signature;
}

bool AmateurKey::verify(SignatureAlgorithm algorithm, std::span<const std::uint8_t> message,
                        std::span<const std::uint8_t> signature) const {
    const auto limit = signature_max_bytes(algorithm);
    if (signature.empty() || signature.size() > limit ||
        (algorithm != SignatureAlgorithm::falcon_1024 && signature.size() != limit)) return false;
    if (algorithm == SignatureAlgorithm::mac) {
        if (!can_sign()) return false;
        std::array<std::uint8_t, mac_bytes> expected{};
        group_mac(key_->mac.bytes, message, expected);
        const auto matches = CRYPTO_memcmp(signature.data(), expected.data(), expected.size()) == 0;
        OPENSSL_cleanse(expected.data(), expected.size());
        return matches;
    }
    if (algorithm == SignatureAlgorithm::rsa_4096) {
        Digest context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        EVP_PKEY_CTX* parameters = nullptr;
        if (!context || EVP_DigestVerifyInit(context.get(), &parameters, EVP_sha256(), nullptr, key_->rsa.get()) != 1)
            key_error("Cannot initialize Fast RSA-PSS verification");
        set_pss_parameters(parameters);
        return EVP_DigestVerify(context.get(), signature.data(), signature.size(),
                                message.data(), message.size()) == 1;
    }
    const auto slot = static_cast<std::size_t>(algorithm) - 1;
    const auto* input = message.empty() ? &empty_message : message.data();
    return datapump_fast_signature_verify(backend_id(algorithm), signature.data(), signature.size(),
                                          input, message.size(), key_->pq[slot].verification.data()) == 1;
}
}
